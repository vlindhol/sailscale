/*
 * Sailscale Settings integration
 * SPDX-License-Identifier: BSD-3-Clause
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import Nemo.DBus 2.0

Page {
    id: root

    // ConnMan VPN connection state: idle, configuration, ready, disconnect, failure
    property string vpnState: "idle"
    property string tailscaleIP: ""
    property string connectionPath: ""
    property bool busy: false
    property bool connectFailed: false

    function applyConnections(connections) {
        connectionPath = ""
        vpnState = "idle"
        tailscaleIP = ""
        for (var i = 0; i < connections.length; i++) {
            var props = connections[i][1]
            if (props && props["Type"] === "sailscale") {
                connectionPath = connections[i][0]
                vpnState = props["State"] || "idle"
                if (props["IPv4"] && props["IPv4"]["Address"]) {
                    tailscaleIP = props["IPv4"]["Address"]
                }
                return
            }
        }
    }

    function refreshStatus() {
        connmanManager.call("GetConnections", [], applyConnections, function() {})
    }

    function toggleConnection() {
        busy = true
        connectFailed = false
        var done = function() {
            busy = false
            refreshStatus()
        }
        var failed = function() {
            connectFailed = true
            done()
        }
        var active = vpnState === "ready" || vpnState === "configuration"
        connmanVPN.call(active ? "Disconnect" : "Connect", [], done, failed)
    }

    // ConnMan VPN D-Bus interface for connect/disconnect
    DBusInterface {
        id: connmanVPN
        bus: DBus.SystemBus
        service: "net.connman.vpn"
        path: root.connectionPath
        iface: "net.connman.vpn.Connection"
    }

    // ConnMan VPN manager, used to find the sailscale connection
    DBusInterface {
        id: connmanManager
        bus: DBus.SystemBus
        service: "net.connman.vpn"
        path: "/"
        iface: "net.connman.vpn.Manager"
    }

    Timer {
        interval: 5000
        running: Qt.application.active
        repeat: true
        // Refresh at once when Settings comes back to the foreground.
        triggeredOnStart: true
        onTriggered: refreshStatus()
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height

        PullDownMenu {
            MenuItem {
                text: qsTr("Open Sailscale app")
                onClicked: {
                    Qt.openUrlExternally("sailscale://")
                }
            }
        }

        Column {
            id: content
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Sailscale")
            }

            // Status section
            SectionHeader {
                text: qsTr("Status")
            }

            DetailItem {
                label: qsTr("State")
                value: {
                    if (connectionPath === "") return qsTr("Not set up")
                    switch (vpnState) {
                    case "ready": return qsTr("Connected")
                    case "configuration": return qsTr("Connecting")
                    case "failure": return qsTr("Connection failed")
                    default: return qsTr("Disconnected")
                    }
                }
            }

            DetailItem {
                label: qsTr("IP address")
                value: tailscaleIP
                visible: tailscaleIP !== ""
            }

            Label {
                visible: vpnState === "failure" || connectFailed
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: qsTr("Sailscale could not connect. Another Tailscale app can run on this device. Stop it and try again.")
                color: Theme.errorColor
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: {
                    if (busy) return qsTr("…")
                    if (vpnState === "ready" || vpnState === "configuration") return qsTr("Disconnect")
                    return qsTr("Connect")
                }
                enabled: !busy && connectionPath !== ""
                onClicked: toggleConnection()
            }

            // Link to full app
            SectionHeader {
                text: qsTr("Advanced")
            }

            BackgroundItem {
                width: parent.width
                onClicked: Qt.openUrlExternally("sailscale://")

                Label {
                    anchors {
                        left: parent.left
                        leftMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }
                    text: qsTr("Open Sailscale for more settings")
                    color: highlighted ? Theme.highlightColor : Theme.primaryColor
                }
            }

            Item {
                width: 1
                height: Theme.paddingLarge
            }
        }
    }
}
