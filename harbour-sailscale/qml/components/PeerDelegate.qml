/*
 * PeerDelegate - List item for a single peer
 *
 * Shows peer name, IPs, and online/reachability indicator.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

ListItem {
    id: peerDelegate

    contentHeight: Theme.itemSizeMedium

    Row {
        anchors {
            left: parent.left
            leftMargin: Theme.horizontalPageMargin
            right: parent.right
            rightMargin: Theme.horizontalPageMargin
            verticalCenter: parent.verticalCenter
        }
        spacing: Theme.paddingMedium

        // Online indicator
        Rectangle {
            width: Theme.iconSizeExtraSmall
            height: width
            radius: width / 2
            color: model.online
                   ? Theme.rgba("green", 0.8)
                   : Theme.rgba(Theme.secondaryColor, 0.3)
            anchors.verticalCenter: parent.verticalCenter
        }

        Column {
            width: parent.width - Theme.iconSizeExtraSmall - Theme.paddingMedium

            // Peer name
            Label {
                width: parent.width
                text: model.name
                color: peerDelegate.highlighted ? Theme.highlightColor : Theme.primaryColor
                truncationMode: TruncationMode.Fade
            }

            // Peer IPs
            Label {
                width: parent.width
                text: model.ips ? model.ips.join(", ") : ""
                color: peerDelegate.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                truncationMode: TruncationMode.Fade
            }
        }
    }

    // Context menu for peer actions
    menu: ContextMenu {
        MenuItem {
            text: qsTr("Copy IP")
            visible: model.ips && model.ips.length > 0
            onClicked: {
                Clipboard.text = model.ips[0]
            }
        }
        MenuItem {
            text: qsTr("Copy name")
            onClicked: {
                Clipboard.text = model.name
            }
        }
    }
}
