/*
 * Sailscale - Tailscale client for Sailfish OS
 *
 * Main entry point. Registers C++ types with the QML engine and starts
 * the Silica application.
 */

#ifdef QT_QML_DEBUG
#include <QtQuick>
#endif

#include <sailfishapp.h>
#include <QGuiApplication>
#include <QQuickView>
#include <QQmlContext>

#include "sailscalecontroller.h"
#include "statusmodel.h"
#include "peermodel.h"
#include "notificationmanager.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    app->setApplicationName("harbour-sailscale");
    app->setOrganizationName("harbour-sailscale");

    QScopedPointer<QQuickView> view(SailfishApp::createView());

    // Create controller and models
    SailscaleController controller;
    PeerModel peerModel;
    NotificationManager notificationManager;

    // Wire up peer model to controller
    QObject::connect(&controller, &SailscaleController::statusChanged,
                     &peerModel, &PeerModel::updateFromStatus);

    // Wire up notifications
    QObject::connect(&controller, &SailscaleController::errorOccurred,
                     &notificationManager, &NotificationManager::showError);
    QObject::connect(&controller, &SailscaleController::keyExpiryWarning,
                     &notificationManager, &NotificationManager::showKeyExpiryWarning);

    // Expose to QML
    view->rootContext()->setContextProperty("sailscale", &controller);
    view->rootContext()->setContextProperty("peerModel", &peerModel);
    view->rootContext()->setContextProperty("notificationManager", &notificationManager);

    view->setSource(SailfishApp::pathTo("qml/harbour-sailscale.qml"));
    view->show();

    return app->exec();
}
