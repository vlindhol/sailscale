/*
 * NotificationManager - Sailfish OS notification integration
 *
 * Uses Sailfish's notification system to show key events:
 * - Errors
 * - Key expiry warnings
 * - Connection state changes
 */

#ifndef NOTIFICATIONMANAGER_H
#define NOTIFICATIONMANAGER_H

#include <QObject>
#include <QString>

class NotificationManager : public QObject
{
    Q_OBJECT

public:
    explicit NotificationManager(QObject *parent = nullptr);

public slots:
    void showError(const QString &error);
    void showKeyExpiryWarning(int daysRemaining);
    void showConnectionLost();
    void showConnectionRestored();

private:
    void showNotification(const QString &summary, const QString &body,
                          const QString &category = QString());

    QString m_lastError;
};

#endif // NOTIFICATIONMANAGER_H
