/*
 * Sailscale Settings integration
 * SPDX-License-Identifier: BSD-3-Clause
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import Nemo.DBus 2.0

Page {
    id: root

    // ConnMan service state: idle, association, configuration, ready, online, disconnect, failure
    property string vpnState: "idle"
    property string tailscaleIP: ""
    property bool serviceFound: false
    property bool busy: false
    property bool connectFailed: false
    property bool checkAfterRefresh: false

    readonly property bool active: vpnState === "ready" || vpnState === "online"
                                   || vpnState === "configuration" || vpnState === "association"

    function applyProperties(props) {
        serviceFound = true
        vpnState = props["State"] || "idle"
        tailscaleIP = (props["IPv4"] && props["IPv4"]["Address"]) ? props["IPv4"]["Address"] : ""
        if (checkAfterRefresh) {
            checkAfterRefresh = false
            connectFailed = !active
        }
    }

    function serviceMissing() {
        serviceFound = false
        vpnState = "idle"
        tailscaleIP = ""
    }

    function refreshStatus() {
        connmanService.call("GetProperties", [], applyProperties, serviceMissing)
    }

    function toggleConnection() {
        busy = true
        connectFailed = false
        var done = function() {
            busy = false
            refreshStatus()
        }
        // Connect can wait for the login and then time out. Check the state afterwards.
        var failed = function() {
            checkAfterRefresh = true
            done()
        }
        connmanService.call(active ? "Disconnect" : "Connect", [], done, failed)
    }

    // The VPN as a ConnMan service. The path comes from Host and Domain in
    // vpn-plugin/sailscale.config (ci/check-connman-path.sh makes sure that they
    // agree). connman-vpnd does not allow Connect on its own
    // Connection objects, so Connect and Disconnect go through this service.
    DBusInterface {
        id: connmanService
        bus: DBus.SystemBus
        service: "net.connman"
        path: "/net/connman/service/vpn_tailscale_sailscale"
        iface: "net.connman.Service"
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
                    if (!serviceFound) return qsTr("Not set up")
                    switch (vpnState) {
                    case "ready":
                    case "online": return qsTr("Connected")
                    case "association":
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
                    if (active) return qsTr("Disconnect")
                    return qsTr("Connect")
                }
                enabled: !busy && serviceFound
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
