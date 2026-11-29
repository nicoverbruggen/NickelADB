#pragma once

#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QFile>

class QDialog;
class QLabel;
class QMenu;
class QWidget;

class DebugSettings : public QObject {
    Q_OBJECT
public:
    static void install(bool (*prepare)(), QString (*model)());
    explicit DebugSettings(QLabel *button);
private slots:
    void openMenu();
    void toggle();
    void dismissForStorage();
    void showStorageDialog();
    void refresh();
private:
    bool eventFilter(QObject *, QEvent *event) override;
    QByteArray controllerState();
    bool cableConnected(const QByteArray &state) const;
    bool storageAvailable();
    QLabel *button;
    QObject *hardware = nullptr;
    bool (*usbPlugged)(const QObject *) = nullptr;
    QPointer<QLabel> storageButton;
    QPointer<QDialog> storageDialog;
    // Nickel deletes its quick-settings view when it closes.
    QPointer<QMenu> menu;
    QPointer<QLabel> status;
    QPointer<QLabel> connection;
    QPointer<QLabel> control;
    QPixmap normalIcon;
    QPixmap switchOn;
    QPixmap switchOff;
    QFile usbState;
};
