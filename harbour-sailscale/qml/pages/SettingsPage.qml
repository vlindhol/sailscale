/*
 * SettingsPage - Configuration options
 *
 * Exposes: hostname, exit-node picker, accept-routes toggle + route list,
 * MagicDNS toggle (default on), key re-auth/reset, and logout.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import "../components"

Page {
    id: settingsPage

    allowedOrientations: Orientation.All

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                text: qsTr("Re-authenticate")
                onClicked: {
                    sailscale.reauthenticate()
                    pageStack.push(Qt.resolvedUrl("LoginPage.qml"))
                }
            }
        }

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Settings")
            }

            // Hostname
            SectionHeader {
                text: qsTr("Device")
            }

            TextField {
                id: hostnameField
                width: parent.width
                label: qsTr("Hostname")
                placeholderText: qsTr("Device name on tailnet")
                text: sailscale.hostname
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: {
                    sailscale.setHostname(text)
                    focus = false
                }
            }

            TextField {
                width: parent.width
                label: qsTr("Control server (used at the next login)")
                placeholderText: qsTr("Tailscale (default)")
                text: sailscale.loginServer
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: {
                    sailscale.loginServer = text
                    focus = false
                }
                onActiveFocusChanged: if (!activeFocus) sailscale.loginServer = text
            }

            // Exit Node
            SectionHeader {
                text: qsTr("Exit Node")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: qsTr("Route all traffic through another device on your tailnet.")
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }

            ExitNodePicker {
                width: parent.width
            }

            // Routes
            SectionHeader {
                text: qsTr("Routes")
            }

            TextSwitch {
                id: acceptRoutesSwitch
                text: qsTr("Accept routes")
                description: qsTr("Allow this device to use subnet routes advertised by other nodes.")
                checked: sailscale.acceptRoutes
                onCheckedChanged: {
                    if (checked !== sailscale.acceptRoutes) {
                        sailscale.setAcceptRoutes(checked)
                    }
                }
            }

            RouteList {
                visible: sailscale.acceptRoutes && sailscale.advertisedRoutes.length > 0
                width: parent.width
            }

            // DNS
            SectionHeader {
                text: qsTr("DNS")
            }

            TextSwitch {
                id: magicDNSSwitch
                text: qsTr("MagicDNS")
                description: qsTr("Use Tailscale DNS to resolve device names on your tailnet.")
                checked: sailscale.magicDNS
                onCheckedChanged: {
                    if (checked !== sailscale.magicDNS) {
                        sailscale.setMagicDNS(checked)
                    }
                }
            }

            // Account
            SectionHeader {
                text: qsTr("Account")
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Log out")
                onClicked: logoutDialog.open()
            }

            // Spacer
            Item {
                width: 1
                height: Theme.paddingLarge
            }
        }

        VerticalScrollDecorator {}
    }

    // Logout confirmation dialog
    Dialog {
        id: logoutDialog

        Column {
            width: parent.width
            spacing: Theme.paddingLarge

            DialogHeader {
                title: qsTr("Log out")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: qsTr("Sign out of this device from your tailnet?")
                color: Theme.highlightColor
                wrapMode: Text.Wrap
            }

            TextSwitch {
                id: wipeKeysSwitch
                text: qsTr("Remove keys")
                description: qsTr("Delete local keys and state. You'll need to re-authenticate to rejoin.")
                checked: true  // Default to wipe for quick re-auth per spec
            }
        }

        onAccepted: {
            sailscale.logout(wipeKeysSwitch.checked)
        }
    }

    Connections {
        target: sailscale
        onLogoutSucceeded: {
            pageStack.pop(pageStack.find(function(page) {
                return page.objectName === "homePage" || page === pageStack.previousPage(settingsPage)
            }))
        }
    }
}
