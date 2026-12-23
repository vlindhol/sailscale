/*
 * HomePage - Main status screen
 *
 * Shows: online state, IP (100.x), key expiry, self status, peer list.
 * Primary CTA reflects state: Log in → Connecting → Connected → Disconnect.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import "../components"

Page {
    id: homePage

    allowedOrientations: Orientation.All

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                text: qsTr("Settings")
                onClicked: pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            }
            MenuItem {
                text: qsTr("Advanced")
                onClicked: pageStack.push(Qt.resolvedUrl("AdvancedPage.qml"))
            }
            MenuItem {
                text: sailscale.connected ? qsTr("Disconnect") : qsTr("Connect")
                enabled: sailscale.connected || !sailscale.otherTailscale
                onClicked: {
                    if (sailscale.connected) {
                        sailscale.disconnect()
                    } else if (sailscale.state === "NeedsLogin") {
                        pageStack.push(Qt.resolvedUrl("LoginPage.qml"))
                    } else {
                        sailscale.connect()
                    }
                }
            }
        }

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Sailscale")
            }

            // Status header with connection state and IP
            StatusHeader {
                width: parent.width
            }

            // Error display (inline)
            Label {
                visible: sailscale.lastError !== ""
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: sailscale.lastError
                color: Theme.errorColor
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
            }

            // Another Tailscale blocks connecting (shared routes)
            Label {
                visible: sailscale.otherTailscale && !sailscale.connected
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: qsTr("Another Tailscale app is running on this device. Stop it before you connect Sailscale.")
                color: Theme.errorColor
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
            }

            // Key expiry warning
            Rectangle {
                visible: sailscale.keyExpiringSoon
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                height: expiryLabel.height + 2 * Theme.paddingSmall
                color: Theme.rgba(Theme.highlightColor, 0.2)
                radius: Theme.paddingSmall

                Label {
                    id: expiryLabel
                    anchors.centerIn: parent
                    width: parent.width - 2 * Theme.paddingMedium
                    text: {
                        var days = sailscale.keyExpiryDays
                        if (days <= 0) return qsTr("Key expired. Re-authenticate to continue.")
                        if (days === 1) return qsTr("Key expires tomorrow")
                        return qsTr("Key expires in %1 days").arg(days)
                    }
                    color: Theme.highlightColor
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            // Primary CTA button
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: {
                    if (sailscale.state === "NeedsLogin") return qsTr("Log in")
                    if (sailscale.connecting) return qsTr("Connecting...")
                    if (sailscale.connected) return qsTr("Connected · %1").arg(sailscale.ip)
                    return qsTr("Connect")
                }
                enabled: !sailscale.connecting
                         && (sailscale.connected || !sailscale.otherTailscale)
                onClicked: {
                    if (sailscale.state === "NeedsLogin") {
                        pageStack.push(Qt.resolvedUrl("LoginPage.qml"))
                    } else if (sailscale.connected) {
                        sailscale.disconnect()
                    } else {
                        sailscale.connect()
                    }
                }
            }

            // Section: Peers
            SectionHeader {
                text: qsTr("Peers")
                visible: peerModel.count > 0
            }

            Repeater {
                model: peerModel
                delegate: PeerDelegate {
                    width: homePage.width
                }
            }

            // Empty state for peers
            Label {
                visible: peerModel.count === 0 && sailscale.connected
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: qsTr("No peers visible yet")
                color: Theme.secondaryHighlightColor
                horizontalAlignment: Text.AlignHCenter
            }

            // Spacer at bottom
            Item {
                width: 1
                height: Theme.paddingLarge
            }
        }

        VerticalScrollDecorator {}
    }

    // Show login page if auth is needed
    Connections {
        target: sailscale
        onAuthURLReceived: {
            if (sailscale.authURL !== "" && sailscale.waitingForAuth) {
                pageStack.push(Qt.resolvedUrl("LoginPage.qml"))
            }
        }
    }
}
