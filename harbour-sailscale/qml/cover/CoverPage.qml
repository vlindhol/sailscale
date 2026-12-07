/*
 * CoverPage - App cover for the Sailfish home screen
 *
 * Shows connection status at a glance with quick actions.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

CoverBackground {
    id: cover

    Column {
        anchors {
            top: parent.top
            topMargin: Theme.paddingLarge
            horizontalCenter: parent.horizontalCenter
        }
        width: parent.width - 2 * Theme.paddingMedium
        spacing: Theme.paddingSmall

        // App name
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Sailscale"
            color: Theme.primaryColor
            font.pixelSize: Theme.fontSizeLarge
        }

        // Status indicator
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.paddingSmall

            Rectangle {
                width: Theme.iconSizeExtraSmall
                height: width
                radius: width / 2
                color: {
                    if (sailscale.connected) return Theme.rgba("green", 0.8)
                    if (sailscale.connecting) return Theme.rgba("orange", 0.8)
                    return Theme.rgba(Theme.secondaryColor, 0.5)
                }
                anchors.verticalCenter: parent.verticalCenter
            }

            Label {
                text: {
                    if (sailscale.connected) return qsTr("Connected")
                    if (sailscale.connecting) return qsTr("Connecting")
                    return qsTr("Disconnected")
                }
                color: Theme.highlightColor
                font.pixelSize: Theme.fontSizeSmall
            }
        }

        // IP address
        Label {
            visible: sailscale.ip !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            text: sailscale.ip
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
            font.family: Theme.fontFamilyHeading
        }

        // Peer count
        Label {
            visible: sailscale.connected
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("%n peer(s)", "", peerModel.count)
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
        }
    }

    // Cover actions
    CoverActionList {
        id: coverActions

        CoverAction {
            iconSource: sailscale.connected
                        ? "image://theme/icon-cover-cancel"
                        : "image://theme/icon-cover-play"
            onTriggered: {
                if (sailscale.connected) {
                    sailscale.disconnect()
                } else {
                    sailscale.connect()
                }
            }
        }

        CoverAction {
            iconSource: "image://theme/icon-cover-refresh"
            onTriggered: sailscale.refreshStatus()
        }
    }
}
