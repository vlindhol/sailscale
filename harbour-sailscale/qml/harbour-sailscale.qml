/*
 * Sailscale - Main QML application
 *
 * Entry point for the Silica app. Sets up the page stack and cover.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import "pages"
import "cover"

ApplicationWindow {
    id: app

    initialPage: Component { HomePage {} }
    cover: Component { CoverPage {} }

    allowedOrientations: defaultAllowedOrientations
}
