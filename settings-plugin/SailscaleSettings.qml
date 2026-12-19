/*
 * Sailscale Settings integration
 * SPDX-License-Identifier: BSD-3-Clause
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import Nemo.DBus 2.0

Page {
    id: root

    property string vpnState: "idle"
    property string tailscaleIP: ""
    property var peers: []
    property bool busy: false
    property bool otherTailscale: false

    function refreshStatus() {
        statusProcess.start("/usr/bin/sailscale-ctl", ["status"])
        conflictProcess.start("/usr/bin/sailscale-ctl", ["conflict"])
    }

    function parseStatus(output) {
        try {
            var status = JSON.parse(output)
            vpnState = status.state || "idle"
            if (status.tailscaleIPs && status.tailscaleIPs.length > 0) {
                tailscaleIP = status.tailscaleIPs[0]
            } else {
                tailscaleIP = ""
            }
            if (status.peers) {
                peers = status.peers
            } else {
                peers = []
            }
        } catch (e) {
            vpnState = "idle"
            tailscaleIP = ""
            peers = []
        }
    }

    // Poll status via sailscale-ctl
    Process {
        id: statusProcess
        onFinished: {
            if (exitCode === 0) {
                parseStatus(readAllStandardOutput())
            }
        }
    }

    // Another Tailscale on the device blocks connecting (see the VPN plugin)
    Process {
        id: conflictProcess
        onFinished: {
            try {
                otherTailscale = exitCode === 0
                        && JSON.parse(readAllStandardOutput()).otherTailscale === true
            } catch (e) {
                otherTailscale = false
            }
        }
    }

    // ConnMan VPN D-Bus interface for connect/disconnect
    DBusInterface {
        id: connmanVPN
        bus: DBus.SystemBus
        service: "net.connman.vpn"
        path: "/net/connman/vpn/connection/sailscale"
        iface: "net.connman.vpn.Connection"
    }

    // ConnMan Manager for finding the sailscale connection
    DBusInterface {
        id: connmanManager
        bus: DBus.SystemBus
        service: "net.connman"
        iface: "net.connman.Manager"
        path: "/"
    }

    Timer {
        id: pollTimer
        interval: 5000
        running: Qt.application.active
        repeat: true
        // Refresh at once when Settings comes back to the foreground.
        triggeredOnStart: true
        onTriggered: refreshStatus()
    }

    Component.onCompleted: refreshStatus()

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
                    switch (vpnState) {
                    case "Running": return qsTr("Connected")
                    case "Starting": return qsTr("Connecting")
                    case "NeedsLogin": return qsTr("Login required")
                    default: return qsTr("Disconnected")
                    }
                }
            }

            DetailItem {
                label: qsTr("IP address")
                value: tailscaleIP || qsTr("—")
                visible: tailscaleIP !== ""
            }

            Label {
                visible: otherTailscale && vpnState !== "Running"
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: qsTr("Another Tailscale app is running on this device. Stop it before you connect Sailscale.")
                color: Theme.errorColor
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
            }

            // Connect/Disconnect button
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: {
                    if (busy) return qsTr("…")
                    if (vpnState === "Running") return qsTr("Disconnect")
                    return qsTr("Connect")
                }
                enabled: !busy && (vpnState === "Running" || !otherTailscale)
                onClicked: {
                    busy = true
                    if (vpnState === "Running") {
                        connmanVPN.call("Disconnect", [], function() {
                            busy = false
                            refreshStatus()
                        }, function(error) {
                            busy = false
                            refreshStatus()
                        })
                    } else {
                        connmanVPN.call("Connect", [], function() {
                            busy = false
                            refreshStatus()
                        }, function(error) {
                            busy = false
                            refreshStatus()
                        })
                    }
                }
            }

            // Peers section
            SectionHeader {
                text: qsTr("Peers")
                visible: peers.length > 0
            }

            Repeater {
                model: peers

                DetailItem {
                    label: modelData.hostName || modelData.dnsName || qsTr("Peer")
                    value: (modelData.tailscaleIPs && modelData.tailscaleIPs[0]) || ""
                }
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
