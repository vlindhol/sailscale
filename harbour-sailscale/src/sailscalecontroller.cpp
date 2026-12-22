/*
 * SailscaleController - Backend interface to sailscale-ctl
 */

#include "sailscalecontroller.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>
#include <QDebug>
#include <QSettings>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>

const QString SailscaleController::SAILSCALE_CTL_PATH = QStringLiteral("/usr/bin/sailscale-ctl");
// The VPN as a ConnMan service. The path comes from Host and Domain in
// vpn-plugin/sailscale.config. connman-vpnd does not allow Connect on its own
// Connection objects, so Connect and Disconnect go through this service.
const QString SailscaleController::CONNMAN_VPN_SERVICE = QStringLiteral("net.connman");
const QString SailscaleController::CONNMAN_CONNECTION_PATH = QStringLiteral("/net/connman/service/vpn_tailscale_sailscale");
const QString SailscaleController::CONNMAN_CONNECTION_IFACE = QStringLiteral("net.connman.Service");
const int SailscaleController::STATUS_POLL_INTERVAL_MS = 2000;
const int SailscaleController::KEY_EXPIRY_WARNING_DAYS = 7;

SailscaleController::SailscaleController(QObject *parent)
    : QObject(parent)
    , m_state(QStringLiteral("Stopped"))
    , m_online(false)
    , m_tun(false)
    , m_acceptRoutes(false)
    , m_magicDNS(true)  // Default on per spec
    , m_waitingForAuth(false)
    , m_otherTailscale(false)
    , m_vpnState(QStringLiteral("idle"))
    , m_vpnPollPending(false)
    , m_currentProcess(nullptr)
{
    m_loginServer = QSettings().value(QStringLiteral("loginServer")).toString();

    // Set up status polling
    QObject::connect(&m_statusTimer, &QTimer::timeout,
                     this, &SailscaleController::onStatusPollTimeout);

    // Pause polling when app is in background to save battery
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged,
                     this, &SailscaleController::onApplicationStateChanged);

    m_statusTimer.start(STATUS_POLL_INTERVAL_MS);

    // Initial status fetch
    refreshStatus();
    refreshVersion();
}

SailscaleController::~SailscaleController()
{
    if (m_currentProcess) {
        m_currentProcess->kill();
        m_currentProcess->waitForFinished(1000);
    }
}

// Property getters

QString SailscaleController::state() const { return m_state; }

bool SailscaleController::isConnected() const
{
    return m_state == QStringLiteral("Running");
}

bool SailscaleController::isConnecting() const
{
    return m_state == QStringLiteral("Starting") ||
           m_state == QStringLiteral("NeedsLogin") ||
           m_vpnState == QStringLiteral("configuration") ||
           m_vpnState == QStringLiteral("association");
}

QString SailscaleController::ip() const
{
    return m_tailscaleIPs.isEmpty() ? QString() : m_tailscaleIPs.first();
}

QStringList SailscaleController::tailscaleIPs() const { return m_tailscaleIPs; }

QString SailscaleController::hostname() const { return m_hostname; }

QString SailscaleController::dnsName() const { return m_dnsName; }

bool SailscaleController::isOnline() const { return m_online; }

QString SailscaleController::keyExpiry() const { return m_keyExpiry; }

int SailscaleController::keyExpiryDays() const
{
    if (m_keyExpiry.isEmpty()) return -1;

    QDateTime expiry = QDateTime::fromString(m_keyExpiry, Qt::ISODate);
    if (!expiry.isValid()) return -1;

    return QDateTime::currentDateTime().daysTo(expiry);
}

bool SailscaleController::isKeyExpiringSoon() const
{
    int days = keyExpiryDays();
    return days >= 0 && days <= KEY_EXPIRY_WARNING_DAYS;
}

QString SailscaleController::exitNode() const { return m_exitNode; }

QVariantList SailscaleController::availableExitNodes() const
{
    QVariantList exits;
    for (const QVariant &peer : m_peers) {
        QVariantMap p = peer.toMap();
        if (p.value(QStringLiteral("exitNode")).toBool() ||
            p.value(QStringLiteral("exitNodeOption")).toBool()) {
            exits.append(peer);
        }
    }
    return exits;
}

bool SailscaleController::acceptRoutes() const { return m_acceptRoutes; }

QStringList SailscaleController::advertisedRoutes() const { return m_advertisedRoutes; }

bool SailscaleController::magicDNS() const { return m_magicDNS; }

QString SailscaleController::authURL() const { return m_authURL; }

bool SailscaleController::isWaitingForAuth() const { return m_waitingForAuth; }

QString SailscaleController::version() const { return m_version; }

QString SailscaleController::daemonVersion() const { return m_daemonVersion; }

bool SailscaleController::otherTailscale() const { return m_otherTailscale; }
QString SailscaleController::loginServer() const { return m_loginServer; }
QString SailscaleController::lastError() const { return m_lastError; }

// Public slots

void SailscaleController::connect()
{
    clearError();
    if (m_otherTailscale) {
        setError(tr("Another Tailscale app is running on this device. Stop it before you connect Sailscale."));
        return;
    }
    callConnection(QStringLiteral("Connect"));
}

void SailscaleController::disconnect()
{
    clearError();
    callConnection(QStringLiteral("Disconnect"));
}

void SailscaleController::login()
{
    clearError();
    m_waitingForAuth = true;
    emit authStateChanged();
    runCommand(QStringLiteral("login"), loginArgs());
}

void SailscaleController::logout(bool wipeKeys)
{
    clearError();
    QStringList args;
    if (!wipeKeys) {
        args << QStringLiteral("--keep-keys");
    }
    runCommand(QStringLiteral("logout"), args);
}

void SailscaleController::setLoginServer(const QString &url)
{
    QString server = url.trimmed();
    while (server.endsWith(QLatin1Char('/'))) {
        server.chop(1);
    }
    // Accept "headscale.example.com" and add the scheme.
    if (!server.isEmpty() && !server.contains(QStringLiteral("://"))) {
        server.prepend(QStringLiteral("https://"));
    }
    if (server == m_loginServer) return;

    m_loginServer = server;
    QSettings().setValue(QStringLiteral("loginServer"), m_loginServer);
    emit loginServerChanged();
}

void SailscaleController::setExitNode(const QString &nodeId)
{
    if (nodeId == m_exitNode) return;

    // Remember last exit node for quick re-enable
    if (!m_exitNode.isEmpty()) {
        m_lastExitNode = m_exitNode;
    }

    m_exitNode = nodeId;
    emit exitNodeChanged();

    QStringList args;
    args << QStringLiteral("--exit-node");
    args << (nodeId.isEmpty() ? QStringLiteral("") : nodeId);
    runCommand(QStringLiteral("set"), args);
}

void SailscaleController::setAcceptRoutes(bool accept)
{
    if (accept == m_acceptRoutes) return;

    m_acceptRoutes = accept;
    emit acceptRoutesChanged();

    QStringList args;
    args << QStringLiteral("--accept-routes");
    args << (accept ? QStringLiteral("true") : QStringLiteral("false"));
    runCommand(QStringLiteral("set"), args);
}

void SailscaleController::setMagicDNS(bool enabled)
{
    if (enabled == m_magicDNS) return;

    m_magicDNS = enabled;
    emit magicDNSChanged();

    QStringList args;
    args << QStringLiteral("--accept-dns");
    args << (enabled ? QStringLiteral("true") : QStringLiteral("false"));
    runCommand(QStringLiteral("set"), args);
}

void SailscaleController::setHostname(const QString &name)
{
    if (name == m_hostname) return;

    QStringList args;
    args << QStringLiteral("--hostname") << name;
    runCommand(QStringLiteral("set"), args);
}

void SailscaleController::refreshStatus()
{
    pollConnection();
}

void SailscaleController::refreshVersion()
{
    runCommand(QStringLiteral("version"));
}

void SailscaleController::reauthenticate()
{
    clearError();
    m_waitingForAuth = true;
    emit authStateChanged();
    runCommand(QStringLiteral("login"), loginArgs());
}

// Private slots

void SailscaleController::onStatusPollTimeout()
{
    // Don't poll if a command is in flight
    if (!m_currentProcess) {
        refreshStatus();
    }
}

void SailscaleController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    QProcess *process = qobject_cast<QProcess*>(sender());
    if (!process) return;

    QByteArray output = process->readAllStandardOutput();
    QByteArray errorOutput = process->readAllStandardError();

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        // The poll can fail while the daemon starts or stops. That is not an error.
        const bool poll = m_currentCommand == QStringLiteral("status")
                          || m_currentCommand == QStringLiteral("conflict");
        if (!poll) {
            QString error = QString::fromUtf8(errorOutput).trimmed();
            if (error.isEmpty()) {
                error = tr("Command failed with exit code %1").arg(exitCode);
            }
            setError(error);
        }
    } else {
        // Parse successful output
        if (m_currentCommand == QStringLiteral("status")) {
            parseStatusOutput(output);
        } else if (m_currentCommand == QStringLiteral("version")) {
            parseVersionOutput(output);
        } else if (m_currentCommand == QStringLiteral("conflict")) {
            bool other = QJsonDocument::fromJson(output).object()
                             .value(QStringLiteral("otherTailscale")).toBool();
            if (other != m_otherTailscale) {
                m_otherTailscale = other;
                emit otherTailscaleChanged();
            }
        } else if (m_currentCommand == QStringLiteral("login")) {
            // Check for auth URL in output
            QString out = QString::fromUtf8(output);
            int urlStart = out.indexOf(QStringLiteral("https://"));
            if (urlStart != -1) {
                // Find end of URL (first whitespace or end of string)
                int urlEnd = urlStart;
                while (urlEnd < out.length() && !out.at(urlEnd).isSpace()) {
                    urlEnd++;
                }
                m_authURL = out.mid(urlStart, urlEnd - urlStart);
                emit authURLChanged();
            }
        } else if (m_currentCommand == QStringLiteral("logout")) {
            m_state = QStringLiteral("NeedsLogin");
            m_tailscaleIPs.clear();
            emit statusChanged();
            emit logoutSucceeded();
        }
    }

    process->deleteLater();
    if (process == m_currentProcess) {
        m_currentProcess = nullptr;
        m_currentCommand.clear();
        m_currentArgs.clear();
    }

    // Process next queued command
    processNextCommand();
}

void SailscaleController::onProcessError(QProcess::ProcessError error)
{
    Q_UNUSED(error)
    QProcess *process = qobject_cast<QProcess*>(sender());
    if (!process) return;

    setError(tr("Failed to run sailscale-ctl: %1").arg(process->errorString()));

    process->deleteLater();
    if (process == m_currentProcess) {
        m_currentProcess = nullptr;
        m_currentCommand.clear();
        m_currentArgs.clear();
    }

    // Process next queued command even after error
    processNextCommand();
}

void SailscaleController::onApplicationStateChanged(Qt::ApplicationState state)
{
    if (state == Qt::ApplicationActive) {
        // App came to foreground, resume polling and refresh immediately
        if (!m_statusTimer.isActive()) {
            m_statusTimer.start(STATUS_POLL_INTERVAL_MS);
            refreshStatus();
        }
    } else if (state == Qt::ApplicationSuspended || state == Qt::ApplicationHidden) {
        // App went to background, stop polling to save battery
        m_statusTimer.stop();
    }
}

// Private methods

void SailscaleController::pollConnection()
{
    if (m_vpnPollPending) return;
    m_vpnPollPending = true;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        CONNMAN_VPN_SERVICE, CONNMAN_CONNECTION_PATH,
        CONNMAN_CONNECTION_IFACE, QStringLiteral("GetProperties"));
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::systemBus().asyncCall(msg), this);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, this,
                     [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QVariantMap> reply = *w;
        m_vpnPollPending = false;
        // No connection (error) means that Sailscale is not set up. Treat it as idle.
        applyConnectionState(reply.isError()
            ? QStringLiteral("idle")
            : reply.value().value(QStringLiteral("State")).toString());
        w->deleteLater();
    });
}

void SailscaleController::callConnection(const QString &method)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        CONNMAN_VPN_SERVICE, CONNMAN_CONNECTION_PATH,
        CONNMAN_CONNECTION_IFACE, method);
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::systemBus().asyncCall(msg), this);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, this,
                     [this, method](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<> reply = *w;
        // Connect can wait for the login and then time out. The state shows the result.
        if (reply.isError() && reply.error().type() != QDBusError::NoReply) {
            const QString detail = reply.error().name() + QStringLiteral(": ") + reply.error().message();
            if (method == QStringLiteral("Connect")) {
                setError(tr("Sailscale could not connect (%1). If another Tailscale app runs on this device, stop it.").arg(detail));
            } else {
                setError(tr("Sailscale could not disconnect (%1).").arg(detail));
            }
        }
        w->deleteLater();
        pollConnection();
    });
}

void SailscaleController::applyConnectionState(const QString &vpnState)
{
    const bool active = vpnState == QStringLiteral("configuration")
                        || vpnState == QStringLiteral("association")
                        || vpnState == QStringLiteral("ready")
                        || vpnState == QStringLiteral("online");
    const bool changed = vpnState != m_vpnState;
    m_vpnState = vpnState;

    if (changed && vpnState == QStringLiteral("failure")) {
        setError(tr("Sailscale could not connect. Another Tailscale app can run on this device. Stop it and try again."));
    }

    if (active) {
        runCommand(QStringLiteral("status"));
        return;
    }

    // The daemon does not run. Skip the status poll: it can only fail.
    if (m_state != QStringLiteral("Stopped") || !m_tailscaleIPs.isEmpty()) {
        m_state = QStringLiteral("Stopped");
        m_tailscaleIPs.clear();
        m_online = false;
        m_peers.clear();
        emit peersChanged(m_peers);
        emit statusChanged();
    } else if (changed) {
        emit statusChanged();
    }
    runCommand(QStringLiteral("conflict"));
}

void SailscaleController::runCommand(const QString &command, const QStringList &args)
{
    // Queue command if one is running
    if (m_currentProcess) {
        // Don't queue duplicate polls
        if (command == QStringLiteral("status") || command == QStringLiteral("conflict")) {
            for (const auto &queued : m_commandQueue) {
                if (queued.first == command) {
                    return;  // Already queued
                }
            }
        }
        m_commandQueue.append(qMakePair(command, args));
        return;
    }

    m_currentProcess = new QProcess(this);
    m_currentCommand = command;
    m_currentArgs = args;

    QObject::connect(m_currentProcess, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                     this, &SailscaleController::onProcessFinished);
    QObject::connect(m_currentProcess, &QProcess::errorOccurred,
                     this, &SailscaleController::onProcessError);

    QStringList fullArgs;
    fullArgs << command << args;

    m_currentProcess->start(SAILSCALE_CTL_PATH, fullArgs);
}

void SailscaleController::processNextCommand()
{
    if (m_commandQueue.isEmpty() || m_currentProcess) {
        return;
    }

    auto next = m_commandQueue.takeFirst();
    runCommand(next.first, next.second);
}

void SailscaleController::parseStatusOutput(const QByteArray &output)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "Failed to parse status JSON:" << parseError.errorString();
        return;
    }

    QJsonObject obj = doc.object();

    QString oldState = m_state;
    m_state = obj.value(QStringLiteral("state")).toString();
    m_tun = obj.value(QStringLiteral("tun")).toBool();

    // Parse IPs
    QJsonArray ips = obj.value(QStringLiteral("tailscaleIPs")).toArray();
    m_tailscaleIPs.clear();
    for (const QJsonValue &ip : ips) {
        m_tailscaleIPs.append(ip.toString());
    }

    // Parse self info
    QJsonObject self = obj.value(QStringLiteral("self")).toObject();
    if (!self.isEmpty()) {
        m_dnsName = self.value(QStringLiteral("name")).toString();
        m_online = self.value(QStringLiteral("online")).toBool();

        // Extract hostname from DNS name (remove .tailnet.ts.net suffix)
        QString dns = m_dnsName;
        int dot = dns.indexOf(QLatin1Char('.'));
        m_hostname = (dot > 0) ? dns.left(dot) : dns;
    }

    // Parse peers for exit node list
    QJsonArray peers = obj.value(QStringLiteral("peers")).toArray();
    m_peers.clear();
    for (const QJsonValue &peerVal : peers) {
        QJsonObject peer = peerVal.toObject();
        QVariantMap peerMap;
        peerMap[QStringLiteral("name")] = peer.value(QStringLiteral("name")).toString();
        peerMap[QStringLiteral("online")] = peer.value(QStringLiteral("online")).toBool();

        QJsonArray peerIps = peer.value(QStringLiteral("ips")).toArray();
        QStringList ipList;
        for (const QJsonValue &ip : peerIps) {
            ipList.append(ip.toString());
        }
        peerMap[QStringLiteral("ips")] = ipList;

        m_peers.append(peerMap);
    }

    // Notify peer model
    emit peersChanged(m_peers);

    // Check if auth completed
    if (m_waitingForAuth && m_state == QStringLiteral("Running")) {
        m_waitingForAuth = false;
        m_authURL.clear();
        emit authStateChanged();
        emit authURLChanged();
        emit loginSucceeded();
    }

    // Check key expiry
    if (isKeyExpiringSoon()) {
        emit keyExpiryWarning(keyExpiryDays());
    }

    emit statusChanged();
}

void SailscaleController::parseVersionOutput(const QByteArray &output)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "Failed to parse version JSON:" << parseError.errorString();
        return;
    }

    QJsonObject obj = doc.object();
    m_version = obj.value(QStringLiteral("tailscale")).toString();
    m_daemonVersion = obj.value(QStringLiteral("daemon")).toString();

    emit versionChanged();
}

void SailscaleController::setError(const QString &error)
{
    m_lastError = error;
    emit errorOccurred(error);
}

QStringList SailscaleController::loginArgs() const
{
    QStringList args;
    if (!m_loginServer.isEmpty()) {
        args << QStringLiteral("--login-server") << m_loginServer;
    }
    return args;
}

void SailscaleController::clearError()
{
    m_lastError.clear();
}
