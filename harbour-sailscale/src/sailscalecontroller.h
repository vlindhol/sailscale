/*
 * SailscaleController - Backend interface to sailscale-ctl
 *
 * Reads the connection state from the ConnMan VPN service, and starts and stops
 * the connection through it. Runs sailscale-ctl commands and parses their JSON
 * output. Polls the daemon status only while the connection is active.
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
#include <QDBusPendingCallWatcher>

class SailscaleController : public QObject
{
    Q_OBJECT

    // Connection state
    Q_PROPERTY(QString state READ state NOTIFY statusChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY statusChanged)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY statusChanged)
    Q_PROPERTY(QString ip READ ip NOTIFY statusChanged)
    Q_PROPERTY(QStringList tailscaleIPs READ tailscaleIPs NOTIFY statusChanged)

    // Self info
    Q_PROPERTY(QString hostname READ hostname NOTIFY statusChanged)
    Q_PROPERTY(QString dnsName READ dnsName NOTIFY statusChanged)
    Q_PROPERTY(bool online READ isOnline NOTIFY statusChanged)

    // Key expiry
    Q_PROPERTY(QString keyExpiry READ keyExpiry NOTIFY statusChanged)
    Q_PROPERTY(int keyExpiryDays READ keyExpiryDays NOTIFY statusChanged)
    Q_PROPERTY(bool keyExpiringSoon READ isKeyExpiringSoon NOTIFY statusChanged)

    // Settings
    Q_PROPERTY(QString exitNode READ exitNode WRITE setExitNode NOTIFY exitNodeChanged)
    Q_PROPERTY(QVariantList availableExitNodes READ availableExitNodes NOTIFY statusChanged)
    Q_PROPERTY(bool acceptRoutes READ acceptRoutes WRITE setAcceptRoutes NOTIFY acceptRoutesChanged)
    Q_PROPERTY(QStringList advertisedRoutes READ advertisedRoutes NOTIFY statusChanged)
    Q_PROPERTY(bool magicDNS READ magicDNS WRITE setMagicDNS NOTIFY magicDNSChanged)

    // Auth
    Q_PROPERTY(QString authURL READ authURL NOTIFY authURLChanged)
    Q_PROPERTY(bool waitingForAuth READ isWaitingForAuth NOTIFY authStateChanged)

    // Version info
    Q_PROPERTY(QString version READ version NOTIFY versionChanged)
    Q_PROPERTY(QString daemonVersion READ daemonVersion NOTIFY versionChanged)

    // Another Tailscale (such as harbour-tailscale) runs on this device
    Q_PROPERTY(bool otherTailscale READ otherTailscale NOTIFY otherTailscaleChanged)

    // Control server for login. Empty means the default Tailscale server.
    Q_PROPERTY(QString loginServer READ loginServer WRITE setLoginServer NOTIFY loginServerChanged)

    // Error state
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorOccurred)

public:
    explicit SailscaleController(QObject *parent = nullptr);
    ~SailscaleController();

    // Property getters
    QString state() const;
    bool isConnected() const;
    bool isConnecting() const;
    QString ip() const;
    QStringList tailscaleIPs() const;

    QString hostname() const;
    QString dnsName() const;
    bool isOnline() const;

    QString keyExpiry() const;
    int keyExpiryDays() const;
    bool isKeyExpiringSoon() const;

    QString exitNode() const;
    QVariantList availableExitNodes() const;
    bool acceptRoutes() const;
    QStringList advertisedRoutes() const;
    bool magicDNS() const;

    QString authURL() const;
    bool isWaitingForAuth() const;

    QString version() const;
    QString daemonVersion() const;

    bool otherTailscale() const;

    QString loginServer() const;

    QString lastError() const;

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
    void refreshVersion();
    void reauthenticate();

signals:
    void statusChanged();
    void peersChanged(const QVariantList &peers);
    void exitNodeChanged();
    void acceptRoutesChanged();
    void magicDNSChanged();
    void authURLChanged();
    void authStateChanged();
    void versionChanged();
    void errorOccurred(const QString &error);
    void otherTailscaleChanged();
    void loginServerChanged();
    void keyExpiryWarning(int daysRemaining);
    void loginSucceeded();
    void logoutSucceeded();

private slots:
    void onStatusPollTimeout();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);
    void onApplicationStateChanged(Qt::ApplicationState state);

private:
    void pollConnection();
    void callConnection(const QString &method);
    void applyConnectionState(const QString &vpnState);
    void runCommand(const QString &command, const QStringList &args = QStringList());
    void parseStatusOutput(const QByteArray &output);
    void parseVersionOutput(const QByteArray &output);
    void setError(const QString &error);
    void clearError();
    QStringList loginArgs() const;

    // Cached status
    QString m_state;
    QStringList m_tailscaleIPs;
    QString m_hostname;
    QString m_dnsName;
    bool m_online;
    bool m_tun;
    QString m_keyExpiry;
    QString m_version;
    QString m_daemonVersion;

    // Settings state
    QString m_exitNode;
    QString m_lastExitNode;  // Remember for quick re-enable
    bool m_acceptRoutes;
    QStringList m_advertisedRoutes;
    bool m_magicDNS;

    // Auth state
    QString m_authURL;
    bool m_waitingForAuth;
    bool m_otherTailscale;
    QString m_loginServer;

    // ConnMan VPN connection state: idle, configuration, ready, disconnect, failure
    QString m_vpnState;
    bool m_vpnPollPending;

    // Runtime
    QTimer m_statusTimer;
    QProcess *m_currentProcess;
    QString m_currentCommand;
    QStringList m_currentArgs;
    QString m_lastError;

    // Command queue (command, args pairs)
    QList<QPair<QString, QStringList>> m_commandQueue;

    // Peers (for exit node list and peer model)
    QVariantList m_peers;

    void processNextCommand();

    static const QString SAILSCALE_CTL_PATH;
    static const QString CONNMAN_VPN_SERVICE;
    static const QString CONNMAN_CONNECTION_PATH;
    static const QString CONNMAN_CONNECTION_IFACE;
    static const int STATUS_POLL_INTERVAL_MS;
    static const int KEY_EXPIRY_WARNING_DAYS;
};

#endif // SAILSCALECONTROLLER_H
