/*
 * NotificationManager - Sailfish OS notification integration
 */

#include "notificationmanager.h"

#include <QDebug>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QVariantMap>

NotificationManager::NotificationManager(QObject *parent)
    : QObject(parent)
{
}

void NotificationManager::showError(const QString &error)
{
    // The status poll repeats the same error every few seconds. Show it once.
    if (error == m_lastError) {
        return;
    }
    m_lastError = error;
    showNotification(tr("Sailscale Error"), error, QStringLiteral("x-nemo.sailscale.error"));
}

void NotificationManager::showKeyExpiryWarning(int daysRemaining)
{
    QString body;
    if (daysRemaining <= 0) {
        body = tr("Your Tailscale key has expired. Re-authenticate to continue.");
    } else if (daysRemaining == 1) {
        body = tr("Your Tailscale key expires tomorrow.");
    } else {
        body = tr("Your Tailscale key expires in %1 days.").arg(daysRemaining);
    }
    showNotification(tr("Key Expiry Warning"), body, QStringLiteral("x-nemo.sailscale.warning"));
}

void NotificationManager::showConnectionLost()
{
    showNotification(tr("Sailscale Disconnected"),
                     tr("Connection to tailnet lost."),
                     QStringLiteral("x-nemo.sailscale.connection"));
}

void NotificationManager::showConnectionRestored()
{
    showNotification(tr("Sailscale Connected"),
                     tr("Connection to tailnet restored."),
                     QStringLiteral("x-nemo.sailscale.connection"));
}

void NotificationManager::showNotification(const QString &summary, const QString &body,
                                           const QString &category)
{
    // Use Sailfish's notification D-Bus interface
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify")
    );

    QStringList actions;
    QVariantMap hints;
    if (!category.isEmpty()) {
        hints[QStringLiteral("category")] = category;
    }
    hints[QStringLiteral("x-nemo-preview-summary")] = summary;
    hints[QStringLiteral("x-nemo-preview-body")] = body;

    msg << QStringLiteral("harbour-sailscale")  // app_name
        << quint32(0)                           // replaces_id
        << QStringLiteral("harbour-sailscale")  // app_icon
        << summary                              // summary
        << body                                 // body
        << actions                              // actions
        << hints                                // hints
        << qint32(-1);                          // expire_timeout

    QDBusConnection::sessionBus().send(msg);
}
