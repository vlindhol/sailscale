/*
 * AppState - the state of the app and the rules that change it
 */

#include "appstate.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

const int KEY_EXPIRY_WARNING_DAYS = 7;

QString tr(const char *text)
{
    return QCoreApplication::translate("AppState", text);
}

int daysUntil(const QString &isoDate, const QDateTime &now)
{
    if (isoDate.isEmpty()) return -1;
    const QDateTime expiry = QDateTime::fromString(isoDate, Qt::ISODate);
    return expiry.isValid() ? now.daysTo(expiry) : -1;
}

// Why Connect failed. The plugin's error code does not get to the app
// (ConnMan only gives a general error), so use what the app knows.
QString connectFailedMessage(const AppState &s, const QString &errorName,
                             const QString &detail)
{
    if (s.otherTailscale) {
        return tr("Another Tailscale app is running on this device. Stop it before you connect Sailscale.");
    }
    if (s.backendState == QStringLiteral("NeedsLogin")) {
        return tr("Sailscale could not connect because the login is not complete. Log in and try again.");
    }
    if (errorName == QStringLiteral("net.connman.Error.PermissionDenied")) {
        return tr("The system did not let Sailscale connect (%1).").arg(detail);
    }
    // The sandbox can hide another Tailscale from the app (issue #20), but
    // the plugin still refuses to connect. So keep the hint here.
    const QString shown = errorName.isEmpty() ? detail : errorName + QStringLiteral(": ") + detail;
    if (!shown.isEmpty()) {
        return tr("Sailscale could not connect (%1). If another Tailscale app runs on this device, stop it.").arg(shown);
    }
    return tr("Sailscale could not connect. If another Tailscale app runs on this device, stop it.");
}

Effect effect(Effect::Type type, const QString &text = QString(),
              const QStringList &args = QStringList())
{
    Effect e;
    e.type = type;
    e.text = text;
    e.args = args;
    return e;
}

Effect runCommand(const QString &command, const QStringList &args = QStringList())
{
    return effect(Effect::RunCommand, command, args);
}

QStringList loginArgs(const AppState &s)
{
    QStringList args;
    if (!s.loginServer.isEmpty()) {
        args << QStringLiteral("--login-server") << s.loginServer;
    }
    return args;
}

QString normalizeServer(const QString &url)
{
    QString server = url.trimmed();
    while (server.endsWith(QLatin1Char('/'))) {
        server.chop(1);
    }
    // Accept "headscale.example.com" and add the scheme.
    if (!server.isEmpty() && !server.contains(QStringLiteral("://"))) {
        server.prepend(QStringLiteral("https://"));
    }
    return server;
}

void applyStatus(AppState &s, QList<Effect> &effects, const QByteArray &output,
                 const QDateTime &now)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);
    if (parseError.error != QJsonParseError::NoError) return;

    const QJsonObject obj = doc.object();
    s.backendState = obj.value(QStringLiteral("state")).toString();

    s.tailscaleIPs.clear();
    for (const QJsonValue &ip : obj.value(QStringLiteral("tailscaleIPs")).toArray()) {
        s.tailscaleIPs.append(ip.toString());
    }

    const QJsonObject self = obj.value(QStringLiteral("self")).toObject();
    if (!self.isEmpty()) {
        s.dnsName = self.value(QStringLiteral("name")).toString();
        s.online = self.value(QStringLiteral("online")).toBool();
        // The host name is the DNS name without the tailnet suffix.
        const int dot = s.dnsName.indexOf(QLatin1Char('.'));
        s.hostname = dot > 0 ? s.dnsName.left(dot) : s.dnsName;
    }

    s.peers.clear();
    for (const QJsonValue &peerVal : obj.value(QStringLiteral("peers")).toArray()) {
        const QJsonObject peer = peerVal.toObject();
        QVariantMap p;
        p[QStringLiteral("name")] = peer.value(QStringLiteral("name")).toString();
        p[QStringLiteral("online")] = peer.value(QStringLiteral("online")).toBool();
        QStringList ips;
        for (const QJsonValue &ip : peer.value(QStringLiteral("ips")).toArray()) {
            ips.append(ip.toString());
        }
        p[QStringLiteral("ips")] = ips;
        s.peers.append(p);
    }

    s.keyExpiryDays = daysUntil(s.keyExpiry, now);

    if (s.waitingForAuth && s.backendState == QStringLiteral("Running")) {
        s.waitingForAuth = false;
        s.authURL.clear();
        effects << effect(Effect::LoginSucceeded);
    }
}

void applyLoginOutput(AppState &s, QList<Effect> &effects, const QByteArray &output)
{
    const QString out = QString::fromUtf8(output);
    const int start = out.indexOf(QStringLiteral("https://"));
    if (start == -1) return;
    int end = start;
    while (end < out.length() && !out.at(end).isSpace()) {
        end++;
    }
    s.authURL = out.mid(start, end - start);
    if (s.waitingForAuth) {
        effects << effect(Effect::AuthURLReceived);
    }
}

void applyCommandFinished(AppState &s, QList<Effect> &effects, const Event &e)
{
    const QString &command = e.text;
    if (!e.flag) {
        // A poll can fail while the daemon starts or stops. That is not an error.
        if (isPollCommand(command)) return;
        s.error = e.detail.trimmed();
        if (s.error.isEmpty()) {
            s.error = tr("Command failed with exit code %1").arg(e.exitCode);
        }
        if (command == QStringLiteral("login")) {
            s.waitingForAuth = false;
        }
        return;
    }

    if (command == QStringLiteral("status")) {
        applyStatus(s, effects, e.output, e.now);
    } else if (command == QStringLiteral("version")) {
        const QJsonObject obj = QJsonDocument::fromJson(e.output).object();
        s.version = obj.value(QStringLiteral("tailscale")).toString();
        s.daemonVersion = obj.value(QStringLiteral("daemon")).toString();
    } else if (command == QStringLiteral("conflict")) {
        s.otherTailscale = QJsonDocument::fromJson(e.output).object()
                               .value(QStringLiteral("otherTailscale")).toBool();
    } else if (command == QStringLiteral("login")) {
        applyLoginOutput(s, effects, e.output);
    } else if (command == QStringLiteral("logout")) {
        s.backendState = QStringLiteral("NeedsLogin");
        s.tailscaleIPs.clear();
        effects << effect(Effect::LogoutSucceeded);
    }
}

void applyConnManState(AppState &s, QList<Effect> &effects, const QString &vpnState)
{
    const bool changed = vpnState != s.vpnState;
    s.vpnState = vpnState;

    if (changed && vpnState == QStringLiteral("failure")) {
        s.error = connectFailedMessage(s, QString(), QString());
    }

    if (isVpnActive(vpnState)) {
        effects << runCommand(QStringLiteral("status"));
        return;
    }

    // The daemon does not run. Skip the status poll: it can only fail.
    s.backendState = QStringLiteral("Stopped");
    s.tailscaleIPs.clear();
    s.online = false;
    s.peers.clear();
    effects << runCommand(QStringLiteral("conflict"));
}

} // namespace

bool AppState::operator==(const AppState &o) const
{
    return vpnState == o.vpnState
        && backendState == o.backendState
        && tailscaleIPs == o.tailscaleIPs
        && hostname == o.hostname
        && dnsName == o.dnsName
        && online == o.online
        && keyExpiry == o.keyExpiry
        && keyExpiryDays == o.keyExpiryDays
        && peers == o.peers
        && exitNode == o.exitNode
        && acceptRoutes == o.acceptRoutes
        && advertisedRoutes == o.advertisedRoutes
        && magicDNS == o.magicDNS
        && loginServer == o.loginServer
        && authURL == o.authURL
        && waitingForAuth == o.waitingForAuth
        && otherTailscale == o.otherTailscale
        && version == o.version
        && daemonVersion == o.daemonVersion
        && error == o.error;
}

Event Event::logout(bool wipeKeys)
{
    Event e(Logout);
    e.flag = wipeKeys;
    return e;
}

Event Event::setExitNode(const QString &nodeId)
{
    Event e(SetExitNode);
    e.text = nodeId;
    return e;
}

Event Event::setAcceptRoutes(bool accept)
{
    Event e(SetAcceptRoutes);
    e.flag = accept;
    return e;
}

Event Event::setMagicDNS(bool enabled)
{
    Event e(SetMagicDNS);
    e.flag = enabled;
    return e;
}

Event Event::setHostname(const QString &name)
{
    Event e(SetHostname);
    e.text = name;
    return e;
}

Event Event::setLoginServer(const QString &url)
{
    Event e(SetLoginServer);
    e.text = url;
    return e;
}

Event Event::connManState(const QString &state)
{
    Event e(ConnManState);
    e.text = state;
    return e;
}

Event Event::connManCallFailed(const QString &method, const QString &errorName,
                               const QString &message)
{
    Event e(ConnManCallFailed);
    e.text = method;
    e.errorName = errorName;
    e.detail = message;
    return e;
}

Event Event::commandFinished(const QString &command, bool ok, int exitCode,
                             const QByteArray &output, const QString &errorOutput,
                             const QDateTime &now)
{
    Event e(CommandFinished);
    e.text = command;
    e.flag = ok;
    e.exitCode = exitCode;
    e.output = output;
    e.detail = errorOutput;
    e.now = now;
    return e;
}

Event Event::commandStartFailed(const QString &command, const QString &detail)
{
    Event e(CommandStartFailed);
    e.text = command;
    e.detail = detail;
    return e;
}

bool isPollCommand(const QString &command)
{
    return command == QStringLiteral("status") || command == QStringLiteral("conflict");
}

bool isVpnActive(const QString &vpnState)
{
    return vpnState == QStringLiteral("configuration")
        || vpnState == QStringLiteral("association")
        || vpnState == QStringLiteral("ready")
        || vpnState == QStringLiteral("online");
}

bool isKeyExpiringSoon(const AppState &s)
{
    return s.keyExpiryDays >= 0 && s.keyExpiryDays <= KEY_EXPIRY_WARNING_DAYS;
}

Transition reduce(const AppState &old, const Event &e)
{
    Transition t;
    t.state = old;
    AppState &s = t.state;
    QList<Effect> &effects = t.effects;

    // A user action starts again. Its result decides the next error.
    if (e.isUserAction()) {
        s.error.clear();
    }

    switch (e.type) {
    case Event::Connect:
        if (s.otherTailscale) {
            s.error = connectFailedMessage(s, QString(), QString());
        } else {
            effects << effect(Effect::CallConnMan, QStringLiteral("Connect"));
        }
        break;
    case Event::Disconnect:
        effects << effect(Effect::CallConnMan, QStringLiteral("Disconnect"));
        break;
    case Event::Login:
        s.waitingForAuth = true;
        effects << runCommand(QStringLiteral("login"), loginArgs(s));
        break;
    case Event::Logout:
        effects << runCommand(QStringLiteral("logout"),
                              e.flag ? QStringList() : QStringList(QStringLiteral("--keep-keys")));
        break;
    case Event::SetExitNode:
        if (e.text != s.exitNode) {
            s.exitNode = e.text;
            effects << runCommand(QStringLiteral("set"),
                                  QStringList() << QStringLiteral("--exit-node") << e.text);
        }
        break;
    case Event::SetAcceptRoutes:
        if (e.flag != s.acceptRoutes) {
            s.acceptRoutes = e.flag;
            effects << runCommand(QStringLiteral("set"),
                                  QStringList() << QStringLiteral("--accept-routes")
                                                << (e.flag ? QStringLiteral("true") : QStringLiteral("false")));
        }
        break;
    case Event::SetMagicDNS:
        if (e.flag != s.magicDNS) {
            s.magicDNS = e.flag;
            effects << runCommand(QStringLiteral("set"),
                                  QStringList() << QStringLiteral("--accept-dns")
                                                << (e.flag ? QStringLiteral("true") : QStringLiteral("false")));
        }
        break;
    case Event::SetHostname:
        if (e.text != s.hostname) {
            effects << runCommand(QStringLiteral("set"),
                                  QStringList() << QStringLiteral("--hostname") << e.text);
        }
        break;
    case Event::SetLoginServer: {
        const QString server = normalizeServer(e.text);
        if (server != s.loginServer) {
            s.loginServer = server;
            effects << effect(Effect::SaveLoginServer, server);
        }
        break;
    }
    case Event::Started:
        effects << runCommand(QStringLiteral("version"));
        break;
    case Event::ConnManState:
        applyConnManState(s, effects, e.text);
        break;
    case Event::ConnManCallFailed:
        if (e.text == QStringLiteral("Connect")) {
            s.error = connectFailedMessage(s, e.errorName, e.detail);
        } else {
            s.error = tr("Sailscale could not disconnect (%1: %2).").arg(e.errorName, e.detail);
        }
        break;
    case Event::CommandFinished:
        applyCommandFinished(s, effects, e);
        break;
    case Event::CommandStartFailed:
        s.error = tr("Failed to run sailscale-ctl: %1").arg(e.detail);
        break;
    }

    // Notifications come from changes, so a repeated poll result shows
    // nothing new. A user action clears the error, so after it the same
    // error shows a notification again.
    if (!s.error.isEmpty() && s.error != old.error) {
        effects << effect(Effect::ShowError, s.error);
    }
    if (isKeyExpiringSoon(s) && !isKeyExpiringSoon(old)) {
        Effect expiry = effect(Effect::ShowKeyExpiry);
        expiry.number = s.keyExpiryDays;
        effects << expiry;
    }
    if (s.peers != old.peers) {
        effects << effect(Effect::PeersChanged);
    }
    return t;
}
