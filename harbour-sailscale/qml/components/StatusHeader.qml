/*
 * StatusHeader - Connection status display component
 *
 * Shows online state, IP address, and self status at a glance.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

Column {
    id: statusHeader

    spacing: Theme.paddingSmall

    // Connection status icon and text
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.paddingMedium

        Rectangle {
            width: Theme.iconSizeSmall
            height: width
            radius: width / 2
            color: {
                if (sailscale.connected) return Theme.rgba("green", 0.8)
                if (sailscale.connecting) return Theme.rgba("orange", 0.8)
                return Theme.rgba(Theme.secondaryColor, 0.5)
            }
            anchors.verticalCenter: parent.verticalCenter

            // Pulse animation when connecting
            SequentialAnimation on opacity {
                running: sailscale.connecting
                loops: Animation.Infinite
                NumberAnimation { to: 0.3; duration: 500 }
                NumberAnimation { to: 1.0; duration: 500 }
            }
        }

        Label {
            text: {
                if (sailscale.connected) return qsTr("Connected")
                if (sailscale.connecting) return qsTr("Connecting")
                if (sailscale.state === "NeedsLogin") return qsTr("Logged out")
                return qsTr("Disconnected")
            }
            color: Theme.highlightColor
            font.pixelSize: Theme.fontSizeLarge
        }
    }

    // IP address display
    Label {
        visible: sailscale.ip !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        text: sailscale.ip
        color: Theme.primaryColor
        font.pixelSize: Theme.fontSizeMedium
        font.family: Theme.fontFamilyHeading
    }

    // Additional IPs (if more than one)
    Label {
        visible: sailscale.tailscaleIPs.length > 1
        anchors.horizontalCenter: parent.horizontalCenter
        text: sailscale.tailscaleIPs.slice(1).join(", ")
        color: Theme.secondaryColor
        font.pixelSize: Theme.fontSizeSmall
    }

    // Self name
    Label {
        visible: sailscale.dnsName !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        text: sailscale.dnsName
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeSmall
    }
}
