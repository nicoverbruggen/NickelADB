#pragma once

#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QFile>
#include <QStringList>

class QDialog;
class QLabel;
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
    void watchCable(QWidget *view);
    QLabel *button;
    QObject *hardware = nullptr;
    bool (*usbPlugged)(const QObject *) = nullptr;
    QPointer<QLabel> storageButton;
    QPointer<QDialog> storageDialog;
    // The popup deletes itself on close.
    QPointer<QWidget> menu;
    QPointer<QLabel> status;
    QPointer<QLabel> connection;
    QPointer<QLabel> control;
    QPixmap normalIcon;
    QPixmap selectedIcon;
    QPixmap switchOn;
    QPixmap switchOff;
    QFile usbState;
    QStringList connectorStates;
    QStringList usbSupplyStates;
};
