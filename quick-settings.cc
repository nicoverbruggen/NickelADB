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
#include <QBitmap>
#include <QMenu>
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
using Constructor = void (*)(void *, QWidget *);
const auto makeIcon = symbol<Constructor>("_ZN13StatusBarIconC1EP7QWidget");
const auto reverseIcon = symbol<void (*)(QWidget *)>("_ZN10TouchLabel13reverseColorsEv");
const auto restoreIcon = symbol<void (*)(QWidget *)>("_ZN10TouchLabel13defaultColorsEv");
using SetPixmap = void (*)(QWidget *, const QPixmap &);
const auto setSelected = symbol<SetPixmap>("_ZN10TouchLabel17setSelectedPixmapERK7QPixmap");
const auto setDeselected = symbol<SetPixmap>("_ZN10TouchLabel19setDeselectedPixmapERK7QPixmap");
const auto makeMenu = symbol<Constructor>("_ZN26WirelessQuickSettingsPopupC1EP7QWidget");
const auto switchState = symbol<void (*)(QWidget *, bool)>("_ZN26WirelessQuickSettingsPopup16setWirelessStateEb");
const auto positionMenu = symbol<QPoint (*)(QWidget *, QWidget *)>("_ZN15NickelTouchMenu13popupPositionEP7QWidget");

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

void attach(QWidget *light)
{
    QWidget *bar = light->parentWidget()->parentWidget();
    auto layout = bar ? qobject_cast<QBoxLayout *>(bar->layout()) : nullptr;
    auto clock = bar ? bar->findChild<QLabel *>("timeLabel", Qt::FindDirectChildrenOnly) : nullptr;
    if (!layout || !clock || layout->indexOf(clock) < 0 || bar->findChild<QWidget *>("adbIcon"))
        return;
    // ARM Qt 5 object sizes used by this firmware's Ui_StatusBarView and
    // WirelessQuickSettingsPopupController. install() checks the firmware.
    auto button = static_cast<QLabel *>(::operator new(192));
    makeIcon(button, bar);
    button->setObjectName("adbIcon");
    button->setFixedSize(light->size());
    button->setContentsMargins(light->contentsMargins());
    if (auto label = qobject_cast<QLabel *>(light)) {
        button->setAlignment(label->alignment());
        button->setMargin(label->margin());
    }
    button->setAccessibleName("USB debugging");
    // The clock normally takes up the spare width. Let its text size the
    // label and give that spare width to the space after the button.
    const int index = layout->indexOf(clock);
    auto policy = clock->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Fixed);
    clock->setSizePolicy(policy);
    layout->setStretch(index, 0);
    layout->insertWidget(index + 1, button);
    layout->insertStretch(index + 2);
    new DebugSettings(button);
    button->show();
}
class ToolbarObserver : public QObject {
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::Show && obj->objectName() == "lightIcon"
            && obj->inherits("StatusBarLightIcon"))
            attach(static_cast<QWidget *>(obj));
        return false;
    }
};
}

void DebugSettings::install(bool (*prepare)(), QString (*model)())
{
    QFile version("/mnt/onboard/.kobo/version");
    if (!makeIcon || !reverseIcon || !restoreIcon || !setSelected || !setDeselected ||
        !makeMenu || !switchState || !positionMenu || !version.open(QIODevice::ReadOnly)
        || version.readLine().split(',').value(2) != "4.46.23852")
        return;
    preparePayload = prepare;
    modelName = model;
    command = new QProcess(qApp);
    auto observer = new ToolbarObserver;
    observer->setParent(qApp);
    qApp->installEventFilter(observer);
    for (auto widget : QApplication::allWidgets())
        if (widget->inherits("StatusBarLightIcon") && widget->isVisible())
            attach(widget);
}

DebugSettings::DebugSettings(QLabel *icon)
    : QObject(icon), button(icon), menu(nullptr), status(nullptr), connection(nullptr), control(nullptr)
{
    connect(button, SIGNAL(tapped(bool)), this, SLOT(openMenu()));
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
        menu->move(positionMenu(menu, button));
    return false;
}

QByteArray DebugSettings::controllerState()
{
    return usbState.isOpen() && usbState.seek(0) ? usbState.read(80).trimmed() : QByteArray();
}

bool DebugSettings::cableConnected(const QByteArray &state) const
{
    return state == "configured" || (usbPlugged && usbPlugged(hardware));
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
    const int appearance = !wanted ? 0 : active && configured ? 2 : 1;
    if (!button->property("adbAppearance").isValid() || button->property("adbAppearance").toInt() != appearance) {
        // Nickel bottom-aligns square icon assets within the taller tap area.
        const int side = button->width();
        normalIcon = adbIcon(side, wanted, appearance == 2, false);
        const QPixmap selected = adbIcon(side, wanted, appearance == 2, true);
        setSelected(button, selected);
        setDeselected(button, normalIcon);
        button->setPixmap(menu && menu->isVisible() ? selected : normalIcon);
        button->setProperty("adbAppearance", appearance);
    }
    if (!menu || !control || !status || !connection) return;
    bool pending = command->state() != QProcess::NotRunning;
    const QPixmap &pixmap = wanted ? switchOn : switchOff;
    if (!control->pixmap() || control->pixmap()->cacheKey() != pixmap.cacheKey())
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
    if (storageButton) storageButton->parentWidget()->setEnabled(onboard && !pending && cable);
}

void DebugSettings::openMenu()
{
    if (!menu) {
        auto view = static_cast<QMenu *>(::operator new(204));
        makeMenu(view, button);
        menu = view;
        // Use a separate view with no Wi-Fi controller attached. Its native
        // header, gesture handling and switch artwork belong to the view.
        status = menu->findChild<QLabel *>("wifiStatus");
        control = menu->findChild<QLabel *>("wifiSwitch");
        auto frame = menu->findChild<QWidget *>("frame");
        auto footer = frame ? frame->findChild<QWidget *>("footer", Qt::FindDirectChildrenOnly) : nullptr;
        auto networks = menu->findChild<QWidget *>("networksContainer");
        auto networkList = menu->findChild<QWidget *>("networkList");
        connection = menu->findChild<QLabel *>("stateLabel");
        if (!status || !control || !footer || !networks || !networks->layout() || !connection || !networkList) {
            delete menu;
            menu = nullptr;
            return;
        }
        // Capture the native switch artwork once. Updating the wireless
        // state on later taps would also bring back the network list.
        switchState(menu, true);
        if (control->pixmap()) switchOn = *control->pixmap();
        switchState(menu, false);
        if (control->pixmap()) switchOff = *control->pixmap();
        storageButton = footer->findChild<QLabel *>("wifiSettings");
        if (storageButton && makeDialog && setTitle && setBody && setArtwork && setAccept && setReject
            && plugManager && plugAllowed && connectStorage) {
            storageButton->setText("Connect to computer…");
            storageButton->setAccessibleName(storageButton->text());
            connect(menu, SIGNAL(wifiSettingsTapped()), this, SLOT(dismissForStorage()));
            auto icon = new QLabel(storageButton);
            icon->setObjectName("usbStorageIcon");
            const int side = storageButton->fontMetrics().tightBoundingRect("H").height();
            QImageReader usbIcon(QStringLiteral(":/nickeladb/usb-icon.svg"));
            usbIcon.setScaledSize(QSize(side, side));
            const QImage image = usbIcon.read();
            // Trim the SVG viewBox padding so its ink starts at the switch column.
            const QRect ink = QRegion(QBitmap::fromImage(image.createAlphaMask())).boundingRect();
            icon->setPixmap(QPixmap::fromImage(image.copy(ink)));
            icon->setFixedSize(icon->pixmap()->size());
            icon->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto dim = new QGraphicsOpacityEffect(icon);
            dim->setOpacity(0.4);
            dim->setEnabled(false);
            icon->setGraphicsEffect(dim);
            storageButton->installEventFilter(this);
            if (auto rows = qobject_cast<QBoxLayout *>(footer->layout())) {
                auto divider = new QWidget(footer);
                divider->setFixedHeight(1);
                divider->setStyleSheet("background-color: #666;");
                rows->insertWidget(0, divider);
            }
            footer->show();
            storageButton->show();
        } else {
            footer->hide();
        }
        networkList->hide();
        networks->layout()->addWidget(connection);
        connection->setObjectName("adbConnection");
        connection->setWordWrap(true);
        connection->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        connection->setMinimumHeight(button->height());
        connection->show();
        networks->show();
        control->setAccessibleName("USB debugging");
        connect(view, &QMenu::aboutToShow, this, [this] { reverseIcon(button); });
        connect(view, &QMenu::aboutToHide, this, [this] {
            restoreIcon(button);
            button->setPixmap(normalIcon);
        });
        connect(menu, SIGNAL(toggleWifi()), this, SLOT(toggle()));
    }
    refresh();
    menu->ensurePolished();
    // The Wi-Fi popup sizes itself for its own network list. Give each
    // visible row its native height when the list is replaced by a label.
    auto frame = menu->findChild<QWidget *>("frame");
    auto header = frame->findChild<QWidget *>("header");
    auto footer = frame->findChild<QWidget *>("footer");
    if (header && footer) {
        const int rowHeight = qMax(button->height(), header->sizeHint().height());
        const int detailHeight = qMax(rowHeight, connection->heightForWidth(connection->width()));
        connection->parentWidget()->setFixedHeight(detailHeight);
        if (!footer->isHidden()) footer->setFixedHeight(rowHeight);
        const int frameHeight = rowHeight + detailHeight + (footer->isHidden() ? 0 : rowHeight);
        frame->setFixedHeight(frameHeight);
        menu->setFixedHeight(frameHeight + menu->layout()->contentsMargins().top()
                             + menu->layout()->contentsMargins().bottom());
    }
    menu->adjustSize();
    menu->popup(positionMenu(menu, button));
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
    dialog->open();
}
