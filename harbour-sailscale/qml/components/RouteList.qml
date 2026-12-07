/*
 * RouteList - Display advertised routes
 *
 * Shows subnet routes that are available when accept-routes is enabled.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0

Column {
    id: routeList

    width: parent.width
    spacing: Theme.paddingSmall

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - 2 * Theme.horizontalPageMargin
        text: qsTr("Available routes:")
        color: Theme.highlightColor
        font.pixelSize: Theme.fontSizeSmall
    }

    Repeater {
        model: sailscale.advertisedRoutes

        Label {
            x: Theme.horizontalPageMargin * 2
            width: parent.width - 3 * Theme.horizontalPageMargin
            text: "• " + modelData
            color: Theme.primaryColor
            font.pixelSize: Theme.fontSizeSmall
            font.family: Theme.fontFamilyHeading
        }
    }

    Label {
        visible: sailscale.advertisedRoutes.length === 0
        x: Theme.horizontalPageMargin
        width: parent.width - 2 * Theme.horizontalPageMargin
        text: qsTr("No routes advertised.")
        color: Theme.secondaryColor
        font.pixelSize: Theme.fontSizeSmall
    }
}
