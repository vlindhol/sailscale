/*
 * SailscaleController - Backend interface to sailscale-ctl
 *
 * Keeps the AppState and gives it to QML. Each user action, ConnMan state and
 * command result becomes an Event. reduce() (appstate.h) gives the new state
 * and the effects. This class only does the I/O: it reads the connection state
 * from the ConnMan VPN service, starts and stops the connection through it,
 * and runs sailscale-ctl commands.
 */

#ifndef SAILSCALECONTROLLER_H
#define SAILSCALECONTROLLER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QTimer>
#include <QProcess>
#include <QGuiApplication>

#include "appstate.h"

class SailscaleController : public QObject
{
    Q_OBJECT

    // Connection state
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY stateChanged)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY stateChanged)
    Q_PROPERTY(QString ip READ ip NOTIFY stateChanged)
    Q_PROPERTY(QStringList tailscaleIPs READ tailscaleIPs NOTIFY stateChanged)

    // Self info
    Q_PROPERTY(QString hostname READ hostname NOTIFY stateChanged)
    Q_PROPERTY(QString dnsName READ dnsName NOTIFY stateChanged)
    Q_PROPERTY(bool online READ isOnline NOTIFY stateChanged)

    // Key expiry
    Q_PROPERTY(QString keyExpiry READ keyExpiry NOTIFY stateChanged)
    Q_PROPERTY(int keyExpiryDays READ keyExpiryDays NOTIFY stateChanged)
    Q_PROPERTY(bool keyExpiringSoon READ isKeyExpiringSoon NOTIFY stateChanged)

    // Settings
    Q_PROPERTY(QString exitNode READ exitNode WRITE setExitNode NOTIFY stateChanged)
    Q_PROPERTY(QVariantList availableExitNodes READ availableExitNodes NOTIFY stateChanged)
    Q_PROPERTY(bool acceptRoutes READ acceptRoutes WRITE setAcceptRoutes NOTIFY stateChanged)
    Q_PROPERTY(QStringList advertisedRoutes READ advertisedRoutes NOTIFY stateChanged)
    Q_PROPERTY(bool magicDNS READ magicDNS WRITE setMagicDNS NOTIFY stateChanged)

    // Auth
    Q_PROPERTY(QString authURL READ authURL NOTIFY stateChanged)
    Q_PROPERTY(bool waitingForAuth READ isWaitingForAuth NOTIFY stateChanged)

    // Version info
    Q_PROPERTY(QString version READ version NOTIFY stateChanged)
    Q_PROPERTY(QString daemonVersion READ daemonVersion NOTIFY stateChanged)

    // Another Tailscale (such as harbour-tailscale) runs on this device
    Q_PROPERTY(bool otherTailscale READ otherTailscale NOTIFY stateChanged)

    // Control server for login. Empty means the default Tailscale server.
    Q_PROPERTY(QString loginServer READ loginServer WRITE setLoginServer NOTIFY stateChanged)

    // Error state
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)

public:
    explicit SailscaleController(QObject *parent = nullptr);
    ~SailscaleController();

    QString state() const { return m_state.backendState; }
    bool isConnected() const;
    bool isConnecting() const;
    QString ip() const;
    QStringList tailscaleIPs() const { return m_state.tailscaleIPs; }

    QString hostname() const { return m_state.hostname; }
    QString dnsName() const { return m_state.dnsName; }
    bool isOnline() const { return m_state.online; }

    QString keyExpiry() const { return m_state.keyExpiry; }
    int keyExpiryDays() const { return m_state.keyExpiryDays; }
    bool isKeyExpiringSoon() const;

    QString exitNode() const { return m_state.exitNode; }
    QVariantList availableExitNodes() const;
    bool acceptRoutes() const { return m_state.acceptRoutes; }
    QStringList advertisedRoutes() const { return m_state.advertisedRoutes; }
    bool magicDNS() const { return m_state.magicDNS; }

    QString authURL() const { return m_state.authURL; }
    bool isWaitingForAuth() const { return m_state.waitingForAuth; }

    QString version() const { return m_state.version; }
    QString daemonVersion() const { return m_state.daemonVersion; }

    bool otherTailscale() const { return m_state.otherTailscale; }

    QString loginServer() const { return m_state.loginServer; }

    QString lastError() const { return m_state.error; }

public slots:
    // Connection control
    void connect();
    void disconnect();
    void login();
    void logout(bool wipeKeys = true);

    // Settings
    void setExitNode(const QString &nodeId);
    void setAcceptRoutes(bool accept);
    void setMagicDNS(bool enabled);
    void setHostname(const QString &name);
    void setLoginServer(const QString &url);

    // Actions
    void refreshStatus();
    void reauthenticate();

signals:
    void stateChanged();
    void peersChanged(const QVariantList &peers);
    void errorOccurred(const QString &error);
    void keyExpiryWarning(int daysRemaining);
    void authURLReceived();
    void loginSucceeded();
    void logoutSucceeded();

private slots:
    void onStatusPollTimeout();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);
    void onApplicationStateChanged(Qt::ApplicationState state);

private:
    void dispatch(const Event &event);
    void runEffect(const Effect &effect);
    void pollConnection();
    void callConnection(const QString &method);
    void runCommand(const QString &command, const QStringList &args);
    void finishProcess(QProcess *process);
    void processNextCommand();

    AppState m_state;

    // Runtime
    bool m_vpnPollPending;
    QTimer m_statusTimer;
    QProcess *m_currentProcess;
    QString m_currentCommand;

    // Command queue (command, args pairs)
    QList<QPair<QString, QStringList>> m_commandQueue;

    static const QString SAILSCALE_CTL_PATH;
    static const QString CONNMAN_VPN_SERVICE;
    static const QString CONNMAN_CONNECTION_PATH;
    static const QString CONNMAN_CONNECTION_IFACE;
    static const int STATUS_POLL_INTERVAL_MS;
};

#endif // SAILSCALECONTROLLER_H
