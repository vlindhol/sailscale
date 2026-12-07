/*
 * PeerListPage - Full peer list view
 *
 * Shows all peers with names, IPs, and online/reachability status.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import "../components"

Page {
    id: peerListPage

    allowedOrientations: Orientation.All

    SilicaListView {
        anchors.fill: parent
        model: peerModel

        header: PageHeader {
            title: qsTr("Peers")
        }

        delegate: PeerDelegate {
            width: peerListPage.width
        }

        ViewPlaceholder {
            enabled: peerModel.count === 0
            text: qsTr("No peers")
            hintText: sailscale.connected
                      ? qsTr("No other devices are visible on your tailnet")
                      : qsTr("Connect to see devices on your tailnet")
        }

        VerticalScrollDecorator {}
    }
}
