#include "quick-settings.h"
#include <QApplication>
#include <QBoxLayout>
#include <QDir>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QLabel>
#include <QImageReader>
#include <QGraphicsOpacityEffect>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QMenu>
#include <QDesktopWidget>
#include <QBitmap>
#include <QPainter>
#include <QProcess>
#include <QSocketNotifier>
#include <QTimer>
#include <dlfcn.h>

namespace {
const char base[] = "/usr/local/Kobo/wired-adb/wired-adb.sh";
const char enabled[] = "/mnt/onboard/.adds/nickel-adb/enabled";
const char ready[] = "/tmp/kobo-wired-adb/ready";
bool (*preparePayload)();
QString (*modelName)();
QProcess *command;

template <typename F> F symbol(const char *name)
{
    return reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name));
}
const auto getHardware = symbol<QObject *(*)()>("_ZN15HardwareFactory14sharedInstanceEv");
const auto plugManager = symbol<QObject *(*)()>("_ZN19PlugWorkflowManager14sharedInstanceEv");
const auto plugAllowed = symbol<bool (*)(QObject *)>("_ZN19PlugWorkflowManager14usbPlugAllowedEv");
const auto connectStorage = symbol<void (*)(QObject *)>("_ZN19PlugWorkflowManager18onCancelAndConnectEv");
const auto makeDialog = symbol<QDialog *(*)(QWidget *)>("_ZN25ConfirmationDialogFactory21getConfirmationDialogEP7QWidget");
using DialogText = void (*)(QDialog *, const QString &);
const auto setTitle = symbol<DialogText>("_ZN18ConfirmationDialog8setTitleERK7QString");
const auto setBody = symbol<DialogText>("_ZN18ConfirmationDialog7setTextERK7QString");
const auto setArtwork = symbol<DialogText>("_ZN18ConfirmationDialog16setPixmapFromSvgERK7QString");
const auto setAccept = symbol<DialogText>("_ZN18ConfirmationDialog19setAcceptButtonTextERK7QString");
const auto setReject = symbol<DialogText>("_ZN18ConfirmationDialog19setRejectButtonTextERK7QString");

QPixmap adbIcon(int side, bool enabled, bool connected, bool selected)
{
    QPixmap glyph(side, side);
    glyph.fill(Qt::transparent);
    QPainter p(&glyph);
    p.setRenderHint(QPainter::Antialiasing);
    if (selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawEllipse(QRectF(0, 0, side, side));
        p.setBrush(Qt::NoBrush);
    }
    p.setOpacity(selected || connected ? 1.0 : 0.48);
    p.translate(side / 4., side / 4.);
    static const QPixmap android(QStringLiteral(":/nickeladb/adb-icon.png"));
    QPixmap artwork = android;
    if (selected) {
        QPainter tint(&artwork);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(artwork.rect(), Qt::white);
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(QRectF(0, 0, side / 2., side / 2.), artwork, artwork.rect());
    if (!enabled) {
        p.scale(side / 64., side / 64.);
        p.setPen(QPen(selected ? Qt::black : Qt::white, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(3, 3, 29, 29);
        p.setPen(QPen(selected ? Qt::white : Qt::black, 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(3, 3, 29, 29);
    }
    p.end();
    return glyph;
}

// Use the public Qt widget ABI. The firmware owns the size and layout of
// its private widget subclasses, even when their constructor names match.
class DebugPanel : public QMenu {
public:
    explicit DebugPanel(QWidget *anchor) : QMenu(anchor), anchor(anchor)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
    }

    QSize sizeHint() const override { return layout() ? layout()->sizeHint() : QMenu::sizeHint(); }

    int tip() const { return qMax(4, anchor->width() / 6); }

    void position()
    {
        const QPoint below = anchor->mapToGlobal(QPoint(anchor->width() / 2, anchor->height()));
        const QRect screen = QApplication::desktop()->availableGeometry(anchor);
        move(qBound(screen.left(), below.x() - width() / 2, screen.right() - width() + 1),
             below.y() + tip() / 2);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const int inset = qMax(1, tip() / 6);
        const int x = mapFromGlobal(anchor->mapToGlobal(anchor->rect().center())).x();
        const QRect r = rect().adjusted(tip() - inset, tip(), inset - tip(), -inset);
        QPolygon outline;
        outline << r.topLeft() << QPoint(x - tip(), r.top()) << QPoint(x, inset)
                << QPoint(x + tip(), r.top()) << r.topRight() << r.bottomRight() << r.bottomLeft();
        QPainter p(this);
        p.setPen(QPen(Qt::black, inset * 2));
        p.setBrush(Qt::white);
        p.drawPolygon(outline);
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (!rect().contains(event->pos())) close();
        else QMenu::mousePressEvent(event);
    }
private:
    QWidget *anchor;
};

void attach(QLabel *peer)
{
    auto group = peer->parentWidget();
    auto bar = group ? group->parentWidget() : nullptr;
    if (!bar || !bar->parentWidget() || !bar->parentWidget()->inherits("StatusBarView")
        || bar->findChild<QWidget *>("adbIcon") || peer->size().isEmpty()) return;
    auto clock = bar->findChild<QLabel *>("timeLabel", Qt::FindDirectChildrenOnly);
    auto layout = qobject_cast<QBoxLayout *>(bar->layout());
    if (!clock || !layout) return;
    const int index = layout->indexOf(clock);
    if (index < 0) return;
    auto button = new QLabel(bar);
    button->setObjectName("adbIcon");
    button->setFixedSize(peer->size());
    button->setContentsMargins(peer->contentsMargins());
    button->setAlignment(peer->alignment());
    button->setMargin(peer->margin());
    button->setAccessibleName("USB debugging");
    // The clock normally takes up the spare width. Let its text size the
    // label and give that spare width to the space after the button.
    auto policy = clock->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Fixed);
    clock->setSizePolicy(policy);
    layout->setStretch(index, 0);
    layout->insertWidget(index + 1, button);
    layout->insertStretch(index + 2);
    button->setFont(clock->font());
    new DebugSettings(button);
    button->show();
}
class ToolbarObserver : public QObject {
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::TouchBegin) {
            if (auto panel = dynamic_cast<DebugPanel *>(QApplication::activePopupWidget())) {
                const auto points = static_cast<QTouchEvent *>(event)->touchPoints();
                if (!points.isEmpty() && !panel->geometry().contains(points.first().screenPos().toPoint())) {
                    panel->close();
                    return true;
                }
            }
        }
        if (event->type() != QEvent::Show) return false;
        if (obj->objectName() == "wifiIcon") {
            if (auto peer = qobject_cast<QLabel *>(obj)) attach(peer);
        } else if (qobject_cast<QDialog *>(obj)) {
            if (auto panel = dynamic_cast<DebugPanel *>(QApplication::activePopupWidget())) panel->close();
        }
        return false;
    }
};
}

void DebugSettings::install(bool (*prepare)(), QString (*model)())
{
    QFile version("/mnt/onboard/.kobo/version");
    if (!version.open(QIODevice::ReadOnly)) return;
    const auto parts = version.readLine().split(',').value(2).split('.');
    bool validMinor = false;
    const int minor = parts.value(1).toInt(&validMinor);
    bool validBuild = false;
    const int build = parts.value(2).toInt(&validBuild);
    if (parts.value(0) != "4" || !validMinor || !validBuild ||
        minor < 23 || (minor == 23 && build < 15505)) return;
    preparePayload = prepare;
    modelName = model;
    command = new QProcess(qApp);
    auto observer = new ToolbarObserver;
    observer->setParent(qApp);
    qApp->installEventFilter(observer);
    for (auto widget : QApplication::allWidgets())
        if (widget->isVisible() && widget->objectName() == "wifiIcon") {
            if (auto peer = qobject_cast<QLabel *>(widget)) attach(peer);
        }
}

DebugSettings::DebugSettings(QLabel *icon)
    : QObject(icon), button(icon), menu(nullptr), status(nullptr), connection(nullptr), control(nullptr)
{
    button->setAttribute(Qt::WA_AcceptTouchEvents);
    // Nickel can move the icon group while a menu is open, for example
    // when the Bluetooth status changes.
    for (QWidget *anchor = button; anchor; anchor = anchor->parentWidget())
        anchor->installEventFilter(this);
    connect(command, SIGNAL(finished(int,QProcess::ExitStatus)), this, SLOT(refresh()));
    connect(command, SIGNAL(error(QProcess::ProcessError)), this, SLOT(refresh()));
    hardware = getHardware ? getHardware() : nullptr;
    if (hardware) {
        if (hardware->inherits("iMX508"))
            usbPlugged = symbol<decltype(usbPlugged)>("_ZNK6iMX50812isUSBPluggedEv");
        else if (hardware->inherits("MTK"))
            usbPlugged = symbol<decltype(usbPlugged)>("_ZNK3MTK12isUSBPluggedEv");
        else if (hardware->inherits("AllWinner"))
            usbPlugged = symbol<decltype(usbPlugged)>("_ZNK9AllWinner12isUSBPluggedEv");
        connect(hardware, SIGNAL(usb_plugged()), this, SLOT(refresh()), Qt::QueuedConnection);
        connect(hardware, SIGNAL(usb_unplugged()), this, SLOT(refresh()), Qt::QueuedConnection);
    }
    // extcon describes the physical connector even after the USB gadget is unbound.
    const QDir connectors("/sys/class/extcon");
    for (const auto &entry : connectors.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir connector(entry.absoluteFilePath());
        for (const auto &port : connector.entryList({"cable.*"}, QDir::Dirs)) {
            const QString path = connector.filePath(port);
            QFile name(path + "/name");
            if (name.open(QIODevice::ReadOnly) && name.read(64).trimmed() == "USB")
                connectorStates.append(path + "/state");
        }
    }
    const QDir supplies("/sys/class/power_supply");
    for (const auto &entry : supplies.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = entry.absoluteFilePath();
        QFile type(path + "/type");
        if (type.open(QIODevice::ReadOnly) && type.read(64).trimmed() == "USB")
            usbSupplyStates.append(path + "/online");
    }
    QDir controllers("/sys/class/udc");
    const auto devices = controllers.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (devices.size() == 1) {
        usbState.setFileName(controllers.filePath(devices.first() + "/state"));
        if (usbState.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
            // The kernel signals USB state changes with POLLPRI.
            auto changes = new QSocketNotifier(usbState.handle(), QSocketNotifier::Exception, this);
            connect(changes, SIGNAL(activated(int)), this, SLOT(refresh()));
        }
    }
    // The session creates its directory at startup and removes it on exit.
    // Watch its parent too so the next session gets a fresh watch.
    auto watcher = new QFileSystemWatcher(this);
    auto observeSession = [this, watcher] {
        const QString run = QStringLiteral("/tmp/kobo-wired-adb");
        if (QFileInfo(run).isDir() && !watcher->directories().contains(run))
            watcher->addPath(run);
        refresh();
    };
    connect(watcher, &QFileSystemWatcher::directoryChanged, this, observeSession);
    watcher->addPath("/tmp");
    observeSession();
}

bool DebugSettings::eventFilter(QObject *object, QEvent *event)
{
    if (object == button || object == control || object == storageButton) {
        // Some firmware delivers touch directly, some synthesizes mouse events.
        if (event->type() == QEvent::TouchBegin || event->type() == QEvent::MouseButtonPress)
            return true;
        auto widget = static_cast<QWidget *>(object);
        bool tapped = false;
        if (event->type() == QEvent::TouchEnd) {
            const auto points = static_cast<QTouchEvent *>(event)->touchPoints();
            tapped = points.size() == 1 && widget->rect().contains(points.first().pos().toPoint());
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto mouse = static_cast<QMouseEvent *>(event);
            tapped = mouse->button() == Qt::LeftButton && widget->rect().contains(mouse->pos());
        }
        if (tapped && widget->isEnabled()) {
            if (object == button) openMenu();
            else if (object == control) toggle();
            else dismissForStorage();
            return true;
        }
    }
    if (object == menu && event->type() == QEvent::Hide)
        button->setPixmap(normalIcon);
    if (object == storageButton && event->type() == QEvent::EnabledChange) {
        if (auto icon = storageButton->findChild<QLabel *>("usbStorageIcon"))
            icon->graphicsEffect()->setEnabled(!storageButton->isEnabled());
    }
    if (object == storageButton && event->type() == QEvent::Resize) {
        if (auto icon = storageButton->findChild<QLabel *>("usbStorageIcon")) {
            const int left = storageButton->mapFromGlobal(control->mapToGlobal(QPoint())).x();
            icon->move(left, (storageButton->height() - icon->height()) / 2);
            storageButton->setIndent(left - storageButton->contentsRect().left()
                                     + icon->width() + storageButton->fontMetrics().tightBoundingRect("H").height() * 3 / 4);
        }
    }
    if ((event->type() == QEvent::Move || event->type() == QEvent::Resize) && menu && menu->isVisible())
        static_cast<DebugPanel *>(menu.data())->position();
    return false;
}

QByteArray DebugSettings::controllerState()
{
    return usbState.isOpen() && usbState.seek(0) ? usbState.read(80).trimmed() : QByteArray();
}

bool DebugSettings::cableConnected(const QByteArray &state) const
{
    if (state == "configured") return true;
    bool found = false;
    for (const auto &path : connectorStates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto value = file.read(16).trimmed();
        if (value == "1") return true;
        if (value == "0") found = true;
    }
    if (found) return false;
    for (const auto &path : usbSupplyStates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        bool valid = false;
        const int online = file.read(16).trimmed().toInt(&valid);
        if (!valid || online < 0) continue;
        // Some USB supplies report 2 while connected, even with the gadget suspended.
        if (online > 0) return true;
        found = true;
    }
    return !found && usbPlugged && usbPlugged(hardware);
}

void DebugSettings::watchCable(QWidget *view)
{
    if (connectorStates.isEmpty() && usbSupplyStates.isEmpty()) return;
    // Some connectors only send uevents. Recheck while a cable-dependent
    // control is visible, including while the gadget is disabled.
    auto timer = new QTimer(view);
    connect(timer, &QTimer::timeout, this, &DebugSettings::refresh);
    timer->start(1000);
}

bool DebugSettings::storageAvailable()
{
    return command->state() == QProcess::NotRunning && QFileInfo::exists("/mnt/onboard/.kobo/version")
        && cableConnected(controllerState());
}

void DebugSettings::refresh()
{
    bool active = QFileInfo::exists(ready);
    const QByteArray usb = controllerState();
    const bool cable = cableConnected(usb);
    if (storageDialog && !cable)
        storageDialog->reject();
    const bool configured = usb == "configured";
    bool onboard = QFileInfo::exists("/mnt/onboard/.kobo/version");
    bool wanted = active || (onboard && QFileInfo::exists(enabled));
    const int appearance = !wanted ? 0 : active && cable ? 2 : 1;
    if (!button->property("adbAppearance").isValid() || button->property("adbAppearance").toInt() != appearance) {
        // Nickel bottom-aligns square icon assets within the taller tap area.
        const int side = button->width();
        normalIcon = adbIcon(side, wanted, appearance == 2, false);
        selectedIcon = adbIcon(side, wanted, appearance == 2, true);
        button->setPixmap(menu && menu->isVisible() ? selectedIcon : normalIcon);
        button->setProperty("adbAppearance", appearance);
    }
    if (!menu || !control || !status || !connection) return;
    bool pending = command->state() != QProcess::NotRunning;
    if (switchOn.isNull() || switchOff.isNull())
        control->setText(wanted ? "On" : "Off");
    const QPixmap &pixmap = wanted ? switchOn : switchOff;
    if (!pixmap.isNull() && (!control->pixmap() || control->pixmap()->cacheKey() != pixmap.cacheKey()))
        control->setPixmap(pixmap);
    status->setText(wanted ? "USB DEBUGGING: ON" : "USB DEBUGGING: OFF");
    QString detail;
    if (!onboard)
        detail = "USB storage is connected. Eject it to change debugging.";
    else if (pending)
        detail = "Changing USB debugging…";
    else if (!command->program().isEmpty() && (command->exitCode() != 0
             || command->exitStatus() == QProcess::CrashExit || command->error() == QProcess::FailedToStart))
        detail = "USB debugging could not be changed. Try again.";
    else if (configured)
        detail = active ? "Computer connected. ADB is ready." : "Computer connected. ADB is unavailable.";
    else if (cable && active)
        detail = "USB cable connected. ADB is ready.";
    else if (usb == "suspended")
        detail = "USB connection suspended.";
    else if (cable)
        detail = "USB cable connected.";
    else if (usb.isEmpty() || usb == "not attached" || usb == "not-attached")
        detail = "No USB connection.";
    else if (usb == "addressed" || usb == "default" || usb == "reconnecting")
        detail = "Connecting to computer…";
    else
        detail = "No USB data connection.";
    connection->setText(detail);
    control->setEnabled(onboard && !pending);
    if (storageButton) storageButton->setEnabled(onboard && !pending && cable);
}

void DebugSettings::openMenu()
{
    if (menu) return;
    auto view = new DebugPanel(button);
    menu = view;
    view->installEventFilter(this);
    const int row = button->height();
    const int margin = button->width() * 2 / 3;
    const int border = qMax(1, view->tip() / 3);
    auto rows = new QVBoxLayout(view);
    rows->setContentsMargins(view->tip(), view->tip() + border, view->tip(), border);
    rows->setSpacing(0);
    auto divider = [view, rows] {
        auto line = new QWidget(view);
        line->setFixedHeight(1);
        line->setStyleSheet("background: #666");
        rows->addWidget(line);
    };
    auto tapTarget = [this](QLabel *label) {
        label->setAttribute(Qt::WA_AcceptTouchEvents);
        label->installEventFilter(this);
    };

    auto header = new QHBoxLayout;
    header->setContentsMargins(margin, 0, margin, 0);
    header->setSpacing(button->width() / 6);
    rows->addLayout(header);
    control = new QLabel(view);
    control->setObjectName("adbSwitch");
    control->setAccessibleName("USB debugging");
    control->setAlignment(Qt::AlignCenter);
    control->setMinimumHeight(row);
    switchOn = QPixmap(":/images/widgets/switch_on.png");
    switchOff = QPixmap(":/images/widgets/switch_off.png");
    control->setPixmap(switchOff);
    tapTarget(control);
    header->addWidget(control);
    status = new QLabel(view);
    status->setFont(button->font());
    header->addWidget(status, 1);
    divider();
    connection = new QLabel(view);
    connection->setObjectName("adbConnection");
    QFont body = connection->font();
    body.setPixelSize(qMax(1, row * 3 / 10));
    connection->setFont(body);
    auto details = new QHBoxLayout;
    details->setContentsMargins(margin, 0, margin, 0);
    connection->setMinimumHeight(row);
    connection->setWordWrap(true);
    details->addWidget(connection);
    rows->addLayout(details);

    if (makeDialog && setTitle && setBody && setArtwork && setAccept && setReject &&
        plugManager && plugAllowed && connectStorage) {
        divider();
        storageButton = new QLabel("Connect to computer…", view);
        storageButton->setObjectName("adbStorage");
        storageButton->setAccessibleName(storageButton->text());
        storageButton->setMinimumHeight(row);
        QFont font = connection->font();
        font.setItalic(true);
        storageButton->setFont(font);
        auto icon = new QLabel(storageButton);
        icon->setObjectName("usbStorageIcon");
        const int side = storageButton->fontMetrics().tightBoundingRect("H").height();
        QImageReader usbIcon(QStringLiteral(":/nickeladb/usb-icon.svg"));
        usbIcon.setScaledSize(QSize(side, side));
        const QImage image = usbIcon.read();
        const QRect ink = QRegion(QBitmap::fromImage(image.createAlphaMask())).boundingRect();
        icon->setPixmap(QPixmap::fromImage(image.copy(ink)));
        icon->setFixedSize(icon->pixmap()->size());
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto dim = new QGraphicsOpacityEffect(icon);
        dim->setOpacity(0.4);
        dim->setEnabled(false);
        icon->setGraphicsEffect(dim);
        tapTarget(storageButton);
        rows->addWidget(storageButton);
    }
    refresh();
    const int screenWidth = QApplication::desktop()->availableGeometry(button).width();
    view->setFixedWidth(qMin(screenWidth, row * 15 / 2));
    view->adjustSize();
    view->position();
    button->setPixmap(selectedIcon);
    watchCable(view);
    view->show();
}

void DebugSettings::toggle()
{
    if (command->state() != QProcess::NotRunning || !QFileInfo::exists("/mnt/onboard/.kobo/version"))
        return;
    if (!preparePayload()) return;
    const bool runningOrEnabled = QFileInfo::exists(ready) || QFileInfo::exists(enabled);
    command->start("/bin/sh", {base, runningOrEnabled ? "disable" : "enable", modelName()});
    refresh();
}

void DebugSettings::dismissForStorage()
{
    if (!menu || !storageAvailable()) return;
    menu->close();
    // Nickel captures the background for the dialog. Allow the e-ink popup
    // dismissal to paint before the dialog takes that snapshot.
    QTimer::singleShot(250, this, SLOT(showStorageDialog()));
}

void DebugSettings::showStorageDialog()
{
    if (storageDialog || !storageAvailable()) return;
    QObject *manager = plugManager();
    if (!manager || !plugAllowed(manager)) return;
    if (menu && menu->isVisible()) return;
    // The firmware's plug-event handler can auto-connect. Build its confirmation
    // explicitly so that only the reader's Connect button can start USB storage.
    QDialog *dialog = makeDialog(button->window());
    if (!dialog) return;
    storageDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto trPlug = [](const char *text) { return QApplication::translate("PlugWorkflowManager", text); };
    setTitle(dialog, trPlug("Computer detected"));
    setBody(dialog, trPlug("Would you like to connect your eReader to your computer to manage files?"));
    setArtwork(dialog, QStringLiteral(":/images/dialogs/computer-detected.svg"));
    setAccept(dialog, trPlug("Connect"));
    setReject(dialog, trPlug("Cancel"));
    connect(dialog, &QDialog::accepted, this, [this, manager] {
        if (storageAvailable() && plugAllowed(manager))
            connectStorage(manager);
    });
    watchCable(dialog);
    dialog->open();
}
