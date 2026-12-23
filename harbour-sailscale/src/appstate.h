/*
 * AppState - the state of the app and the rules that change it
 *
 * All input to the app is an Event: a user action, a ConnMan state, or the
 * result of a sailscale-ctl command. reduce() applies one event to the state
 * and returns the new state and the effects to do (run a command, show a
 * notification). reduce() does no I/O, so the unit tests can call it.
 */

#ifndef APPSTATE_H
#define APPSTATE_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>

struct AppState
{
    // ConnMan VPN service state: idle, configuration, ready, disconnect, failure
    QString vpnState = QStringLiteral("idle");

    // Tailscale backend state from `sailscale-ctl status`
    QString backendState = QStringLiteral("Stopped");
    QStringList tailscaleIPs;
    QString hostname;
    QString dnsName;
    bool online = false;
    QString keyExpiry;
    int keyExpiryDays = -1;
    QVariantList peers;

    // Settings
    QString exitNode;
    bool acceptRoutes = false;
    QStringList advertisedRoutes;
    bool magicDNS = true;
    QString loginServer;

    // Login
    QString authURL;
    bool waitingForAuth = false;

    // Another Tailscale (such as harbour-tailscale) runs on this device
    bool otherTailscale = false;

    QString version;
    QString daemonVersion;

    // The error to show. Empty means no error.
    QString error;

    bool operator==(const AppState &o) const;
    bool operator!=(const AppState &o) const { return !(*this == o); }
};

struct Event
{
    enum Type {
        // User actions. Each one clears the error.
        Connect,
        Disconnect,
        Login,
        Logout,
        SetExitNode,
        SetAcceptRoutes,
        SetMagicDNS,
        SetHostname,
        SetLoginServer,

        // Input from the system. These never clear the error.
        Started,
        ConnManState,
        ConnManCallFailed,
        CommandFinished,
        CommandStartFailed,
    };

    Type type;
    QString text;       // Exit node, hostname, server, ConnMan state or method, command
    bool flag = false;  // Setting value, wipe keys, or command success
    int exitCode = 0;
    QByteArray output;
    QString detail;     // Error text
    QString errorName;  // D-Bus error name
    QDateTime now;

    static Event connect() { return Event(Connect); }
    static Event disconnect() { return Event(Disconnect); }
    static Event login() { return Event(Login); }
    static Event logout(bool wipeKeys);
    static Event setExitNode(const QString &nodeId);
    static Event setAcceptRoutes(bool accept);
    static Event setMagicDNS(bool enabled);
    static Event setHostname(const QString &name);
    static Event setLoginServer(const QString &url);
    static Event started() { return Event(Started); }
    static Event connManState(const QString &state);
    static Event connManCallFailed(const QString &method, const QString &errorName,
                                   const QString &message);
    static Event commandFinished(const QString &command, bool ok, int exitCode,
                                 const QByteArray &output, const QString &errorOutput,
                                 const QDateTime &now);
    static Event commandStartFailed(const QString &command, const QString &detail);

    bool isUserAction() const { return type <= SetLoginServer; }

private:
    explicit Event(Type t) : type(t) {}
};

struct Effect
{
    enum Type {
        RunCommand,       // text: command, args
        CallConnMan,      // text: Connect or Disconnect
        ShowError,        // text: message
        ShowKeyExpiry,    // number: days left
        SaveLoginServer,  // text: server
        PeersChanged,
        AuthURLReceived,
        LoginSucceeded,
        LogoutSucceeded,
    };

    Type type;
    QString text;
    QStringList args;
    int number = 0;

    bool operator==(const Effect &o) const
    {
        return type == o.type && text == o.text && args == o.args && number == o.number;
    }
};

struct Transition
{
    AppState state;
    QList<Effect> effects;
};

// Commands that run on a timer. Their failures are not errors.
bool isPollCommand(const QString &command);

// The ConnMan state means that tailscaled runs or starts.
bool isVpnActive(const QString &vpnState);

// The login key expires in 7 days or less.
bool isKeyExpiringSoon(const AppState &state);

Transition reduce(const AppState &state, const Event &event);

#endif // APPSTATE_H
