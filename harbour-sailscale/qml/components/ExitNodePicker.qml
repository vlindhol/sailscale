/*
 * ExitNodePicker - ComboBox for selecting an exit node
 *
 * Shows available exit nodes and remembers the last selection
 * for quick "use last exit node" action.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

Column {
    id: exitNodePicker

    width: parent.width
    spacing: Theme.paddingSmall

    property bool initialized: false

    ComboBox {
        id: exitNodeCombo
        width: parent.width
        label: qsTr("Exit node")
        currentIndex: findCurrentIndex()

        menu: ContextMenu {
            MenuItem {
                text: qsTr("None")
            }
            Repeater {
                model: sailscale.availableExitNodes
                MenuItem {
                    text: modelData.name || modelData.ips[0] || qsTr("Unknown")
                }
            }
        }

        onCurrentIndexChanged: {
            if (!exitNodePicker.initialized) return

            if (currentIndex === 0) {
                // "None" selected
                sailscale.setExitNode("")
            } else if (currentIndex > 0) {
                var nodes = sailscale.availableExitNodes
                if (currentIndex - 1 < nodes.length) {
                    var node = nodes[currentIndex - 1]
                    var nodeId = node.ips && node.ips.length > 0 ? node.ips[0] : ""
                    sailscale.setExitNode(nodeId)
                }
            }
        }

        function findCurrentIndex() {
            if (!sailscale.exitNode || sailscale.exitNode === "") {
                return 0
            }
            var nodes = sailscale.availableExitNodes
            for (var i = 0; i < nodes.length; i++) {
                var node = nodes[i]
                if (node.ips && node.ips.indexOf(sailscale.exitNode) !== -1) {
                    return i + 1  // +1 for "None" entry
                }
            }
            return 0
        }

        Component.onCompleted: {
            exitNodePicker.initialized = true
        }
    }

    // Current exit node status
    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - 2 * Theme.horizontalPageMargin
        visible: sailscale.exitNode !== ""
        text: qsTr("Traffic routed through: %1").arg(sailscale.exitNode)
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeExtraSmall
        wrapMode: Text.Wrap
    }

    // No exit nodes available message
    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - 2 * Theme.horizontalPageMargin
        visible: sailscale.availableExitNodes.length === 0
        text: qsTr("No exit nodes available on your tailnet.")
        color: Theme.secondaryColor
        font.pixelSize: Theme.fontSizeSmall
        wrapMode: Text.Wrap
    }
}
