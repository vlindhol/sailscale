/*
 * AdvancedPage - Advanced settings and diagnostics
 *
 * Shows: networking mode, engine version/update info, and placeholders
 * for deferred server-role/SSH features.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

Page {
    id: advancedPage

    allowedOrientations: Orientation.All

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Advanced")
            }

            // Version info
            SectionHeader {
                text: qsTr("Version")
            }

            DetailItem {
                label: qsTr("Tailscale version")
                value: sailscale.version || qsTr("Unknown")
            }

            DetailItem {
                label: qsTr("Daemon version")
                value: sailscale.daemonVersion || qsTr("Unknown")
            }

            // Network info
            SectionHeader {
                text: qsTr("Network")
            }

            DetailItem {
                label: qsTr("Connection state")
                value: sailscale.state || qsTr("Unknown")
            }

            DetailItem {
                label: qsTr("TUN device")
                value: sailscale.connected ? qsTr("Active") : qsTr("Inactive")
            }

            DetailItem {
                label: qsTr("Tailscale IPs")
                value: sailscale.tailscaleIPs.join(", ") || qsTr("None")
            }

            // Self info
            SectionHeader {
                text: qsTr("This device")
            }

            DetailItem {
                label: qsTr("DNS name")
                value: sailscale.dnsName || qsTr("Not set")
            }

            DetailItem {
                label: qsTr("Hostname")
                value: sailscale.hostname || qsTr("Not set")
            }

            DetailItem {
                label: qsTr("Online")
                value: sailscale.online ? qsTr("Yes") : qsTr("No")
            }

            // Deferred features placeholder
            SectionHeader {
                text: qsTr("Server features")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: qsTr("Subnet router, exit node hosting, and Tailscale SSH are not yet available.")
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }

            // Coming soon items (disabled)
            TextSwitch {
                text: qsTr("Advertise as exit node")
                description: qsTr("Allow other devices to route traffic through this device.")
                enabled: false
                checked: false
            }

            TextSwitch {
                text: qsTr("Tailscale SSH")
                description: qsTr("Accept SSH connections over Tailscale.")
                enabled: false
                checked: false
            }

            // Spacer
            Item {
                width: 1
                height: Theme.paddingLarge
            }
        }

        VerticalScrollDecorator {}
    }
}
