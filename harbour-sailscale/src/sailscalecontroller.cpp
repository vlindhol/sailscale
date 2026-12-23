/*
 * SailscaleController - Backend interface to sailscale-ctl
 */

#include "sailscalecontroller.h"

#include <QDateTime>
#include <QSettings>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

const QString SailscaleController::SAILSCALE_CTL_PATH = QStringLiteral("/usr/bin/sailscale-ctl");
// The VPN as a ConnMan service. The path comes from Host and Domain in
// vpn-plugin/sailscale.config (ci/check-connman-path.sh makes sure that they
// agree). connman-vpnd does not allow Connect on its own
// Connection objects, so Connect and Disconnect go through this service.
const QString SailscaleController::CONNMAN_VPN_SERVICE = QStringLiteral("net.connman");
const QString SailscaleController::CONNMAN_CONNECTION_PATH = QStringLiteral("/net/connman/service/vpn_tailscale_sailscale");
const QString SailscaleController::CONNMAN_CONNECTION_IFACE = QStringLiteral("net.connman.Service");
const int SailscaleController::STATUS_POLL_INTERVAL_MS = 2000;

SailscaleController::SailscaleController(QObject *parent)
    : QObject(parent)
    , m_vpnPollPending(false)
    , m_currentProcess(nullptr)
{
    m_state.loginServer = QSettings().value(QStringLiteral("loginServer")).toString();

    QObject::connect(&m_statusTimer, &QTimer::timeout,
                     this, &SailscaleController::onStatusPollTimeout);

    // Pause polling when app is in background to save battery
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged,
                     this, &SailscaleController::onApplicationStateChanged);

    m_statusTimer.start(STATUS_POLL_INTERVAL_MS);

    dispatch(Event::started());
    pollConnection();
}

SailscaleController::~SailscaleController()
{
    if (m_currentProcess) {
        m_currentProcess->kill();
        m_currentProcess->waitForFinished(1000);
    }
}

bool SailscaleController::isConnected() const
{
    return m_state.backendState == QStringLiteral("Running");
}

bool SailscaleController::isConnecting() const
{
    return m_state.backendState == QStringLiteral("Starting")
        || m_state.backendState == QStringLiteral("NeedsLogin")
        || m_state.vpnState == QStringLiteral("configuration")
        || m_state.vpnState == QStringLiteral("association");
}

QString SailscaleController::ip() const
{
    return m_state.tailscaleIPs.isEmpty() ? QString() : m_state.tailscaleIPs.first();
}

bool SailscaleController::isKeyExpiringSoon() const
{
    return ::isKeyExpiringSoon(m_state);
}

QVariantList SailscaleController::availableExitNodes() const
{
    QVariantList exits;
    for (const QVariant &peer : m_state.peers) {
        const QVariantMap p = peer.toMap();
        if (p.value(QStringLiteral("exitNode")).toBool() ||
            p.value(QStringLiteral("exitNodeOption")).toBool()) {
            exits.append(peer);
        }
    }
    return exits;
}

// Public slots

void SailscaleController::connect() { dispatch(Event::connect()); }
void SailscaleController::disconnect() { dispatch(Event::disconnect()); }
void SailscaleController::login() { dispatch(Event::login()); }
void SailscaleController::reauthenticate() { dispatch(Event::login()); }
void SailscaleController::logout(bool wipeKeys) { dispatch(Event::logout(wipeKeys)); }
void SailscaleController::setExitNode(const QString &nodeId) { dispatch(Event::setExitNode(nodeId)); }
void SailscaleController::setAcceptRoutes(bool accept) { dispatch(Event::setAcceptRoutes(accept)); }
void SailscaleController::setMagicDNS(bool enabled) { dispatch(Event::setMagicDNS(enabled)); }
void SailscaleController::setHostname(const QString &name) { dispatch(Event::setHostname(name)); }
void SailscaleController::setLoginServer(const QString &url) { dispatch(Event::setLoginServer(url)); }

void SailscaleController::refreshStatus()
{
    pollConnection();
}

// The store

void SailscaleController::dispatch(const Event &event)
{
    const Transition t = reduce(m_state, event);
    const bool changed = t.state != m_state;
    m_state = t.state;
    if (changed) {
        emit stateChanged();
    }
    for (const Effect &effect : t.effects) {
        runEffect(effect);
    }
}

void SailscaleController::runEffect(const Effect &effect)
{
    switch (effect.type) {
    case Effect::RunCommand:
        runCommand(effect.text, effect.args);
        break;
    case Effect::CallConnMan:
        callConnection(effect.text);
        break;
    case Effect::ShowError:
        emit errorOccurred(effect.text);
        break;
    case Effect::ShowKeyExpiry:
        emit keyExpiryWarning(effect.number);
        break;
    case Effect::SaveLoginServer:
        QSettings().setValue(QStringLiteral("loginServer"), effect.text);
        break;
    case Effect::PeersChanged:
        emit peersChanged(m_state.peers);
        break;
    case Effect::AuthURLReceived:
        emit authURLReceived();
        break;
    case Effect::LoginSucceeded:
        emit loginSucceeded();
        break;
    case Effect::LogoutSucceeded:
        emit logoutSucceeded();
        break;
    }
}

// Private slots

void SailscaleController::onStatusPollTimeout()
{
    // Don't poll if a command is in flight
    if (!m_currentProcess) {
        pollConnection();
    }
}

void SailscaleController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    QProcess *process = qobject_cast<QProcess*>(sender());
    if (!process || process != m_currentProcess) return;

    const QString command = m_currentCommand;
    const QByteArray output = process->readAllStandardOutput();
    const QString errorOutput = QString::fromUtf8(process->readAllStandardError());
    finishProcess(process);

    dispatch(Event::commandFinished(command, exitStatus == QProcess::NormalExit && exitCode == 0,
                                    exitCode, output, errorOutput,
                                    QDateTime::currentDateTime()));
    processNextCommand();
}

void SailscaleController::onProcessError(QProcess::ProcessError error)
{
    // For other errors, QProcess also sends finished().
    if (error != QProcess::FailedToStart) return;

    QProcess *process = qobject_cast<QProcess*>(sender());
    if (!process || process != m_currentProcess) return;

    const QString command = m_currentCommand;
    const QString detail = process->errorString();
    finishProcess(process);

    dispatch(Event::commandStartFailed(command, detail));
    processNextCommand();
}

void SailscaleController::onApplicationStateChanged(Qt::ApplicationState state)
{
    if (state == Qt::ApplicationActive) {
        // App came to foreground, resume polling and refresh immediately
        if (!m_statusTimer.isActive()) {
            m_statusTimer.start(STATUS_POLL_INTERVAL_MS);
            pollConnection();
        }
    } else if (state == Qt::ApplicationSuspended || state == Qt::ApplicationHidden) {
        // App went to background, stop polling to save battery
        m_statusTimer.stop();
    }
}

// I/O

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
        dispatch(Event::connManState(reply.isError()
            ? QStringLiteral("idle")
            : reply.value().value(QStringLiteral("State")).toString()));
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
            dispatch(Event::connManCallFailed(method, reply.error().name(),
                                              reply.error().message()));
        }
        w->deleteLater();
        pollConnection();
    });
}

void SailscaleController::runCommand(const QString &command, const QStringList &args)
{
    // Queue command if one is running
    if (m_currentProcess) {
        // Don't queue duplicate polls
        if (isPollCommand(command)) {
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

    QObject::connect(m_currentProcess, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                     this, &SailscaleController::onProcessFinished);
    QObject::connect(m_currentProcess, &QProcess::errorOccurred,
                     this, &SailscaleController::onProcessError);

    m_currentProcess->start(SAILSCALE_CTL_PATH, QStringList() << command << args);
}

void SailscaleController::finishProcess(QProcess *process)
{
    process->deleteLater();
    m_currentProcess = nullptr;
    m_currentCommand.clear();
}

void SailscaleController::processNextCommand()
{
    if (m_commandQueue.isEmpty() || m_currentProcess) {
        return;
    }

    auto next = m_commandQueue.takeFirst();
    runCommand(next.first, next.second);
}
