# Sailscale standalone app for Sailfish OS
#
# A Silica QML app providing status, peers, login, and settings UI.
# Communicates with tailscaled via sailscale-ctl.

TARGET = harbour-sailscale
CONFIG += sailfishapp
PKGCONFIG += sailfishapp

QT += qml quick dbus

SOURCES += \
    src/main.cpp \
    src/sailscalecontroller.cpp \
    src/statusmodel.cpp \
    src/peermodel.cpp \
    src/notificationmanager.cpp

HEADERS += \
    src/sailscalecontroller.h \
    src/statusmodel.h \
    src/peermodel.h \
    src/notificationmanager.h

DISTFILES += \
    qml/harbour-sailscale.qml \
    qml/pages/HomePage.qml \
    qml/pages/LoginPage.qml \
    qml/pages/SettingsPage.qml \
    qml/pages/AdvancedPage.qml \
    qml/pages/PeerListPage.qml \
    qml/cover/CoverPage.qml \
    qml/components/StatusHeader.qml \
    qml/components/PeerDelegate.qml \
    qml/components/ExitNodePicker.qml \
    qml/components/RouteList.qml \
    qml/components/QRCodeImage.qml \
    qml/lib/qrcode.js \
    rpm/harbour-sailscale.spec \
    rpm/harbour-sailscale.yaml \
    harbour-sailscale.desktop

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172

# Install app
target.path = /usr/bin

# Desktop file
desktop.files = harbour-sailscale.desktop
desktop.path = /usr/share/applications

INSTALLS += target desktop
