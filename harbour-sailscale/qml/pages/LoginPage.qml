/*
 * LoginPage - Interactive authentication flow
 *
 * Shows the auth URL and QR code. Waits for control-plane approval,
 * then transitions to connected state automatically.
 */

import QtQuick 2.6
import Sailfish.Silica 1.0
import "../components"

Page {
    id: loginPage

    allowedOrientations: Orientation.All

    property bool authInProgress: sailscale.waitingForAuth
    property bool notStarted: !authInProgress && sailscale.authURL === ""

    // QR Code generator
    QRCodeImage {
        id: qrGenerator
        content: sailscale.authURL
        size: Math.min(loginPage.width - 4 * Theme.horizontalPageMargin, 250)
        color: "black"
        background: "white"
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                text: qsTr("Retry")
                visible: sailscale.lastError !== ""
                onClicked: sailscale.login()
            }
        }

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingLarge

            PageHeader {
                title: qsTr("Log in")
            }

            // Status indicator
            BusyIndicator {
                anchors.horizontalCenter: parent.horizontalCenter
                size: BusyIndicatorSize.Large
                running: authInProgress && sailscale.authURL === ""
                visible: running
            }

            // Instructions
            Label {
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: {
                    if (sailscale.authURL !== "") {
                        return qsTr("Open this URL in a browser to authenticate:")
                    } else if (authInProgress) {
                        return qsTr("Starting authentication...")
                    } else {
                        return qsTr("Choose the control server, then log in.")
                    }
                }
                color: Theme.highlightColor
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }

            // Control server, for example a Headscale server
            TextField {
                visible: loginPage.notStarted
                width: parent.width
                label: qsTr("Control server")
                placeholderText: qsTr("Tailscale (default)")
                text: sailscale.loginServer
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: {
                    sailscale.loginServer = text
                    focus = false
                }
                onActiveFocusChanged: if (!activeFocus) sailscale.loginServer = text
            }

            Button {
                visible: loginPage.notStarted
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Log in")
                onClicked: sailscale.login()
            }

            // Auth URL display
            Rectangle {
                visible: sailscale.authURL !== ""
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                height: urlLabel.height + 2 * Theme.paddingMedium
                color: Theme.rgba(Theme.highlightBackgroundColor, 0.1)
                radius: Theme.paddingSmall

                Label {
                    id: urlLabel
                    anchors.centerIn: parent
                    width: parent.width - 2 * Theme.paddingMedium
                    text: sailscale.authURL
                    color: Theme.primaryColor
                    wrapMode: Text.WrapAnywhere
                    font.pixelSize: Theme.fontSizeSmall
                    horizontalAlignment: Text.AlignHCenter
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        Clipboard.text = sailscale.authURL
                    }
                    onPressAndHold: {
                        Clipboard.text = sailscale.authURL
                    }
                }
            }

            // Copy URL hint
            Label {
                visible: sailscale.authURL !== ""
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: qsTr("Tap to copy URL")
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeExtraSmall
                horizontalAlignment: Text.AlignHCenter
            }

            // QR Code
            Rectangle {
                visible: sailscale.authURL !== "" && qrGenerator.svgString !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: qrGenerator.size
                height: qrGenerator.size
                color: "white"
                radius: Theme.paddingSmall

                Image {
                    anchors.fill: parent
                    anchors.margins: Theme.paddingSmall
                    source: qrGenerator.sourceUrl
                    fillMode: Image.PreserveAspectFit
                    smooth: false
                }
            }

            // Waiting indicator
            Row {
                visible: sailscale.authURL !== "" && authInProgress
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.Small
                    running: parent.visible
                }

                Label {
                    text: qsTr("Waiting for browser approval...")
                    color: Theme.secondaryHighlightColor
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            // Error display
            Label {
                visible: sailscale.lastError !== ""
                width: parent.width - 2 * Theme.horizontalPageMargin
                x: Theme.horizontalPageMargin
                text: sailscale.lastError
                color: Theme.errorColor
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }

            // Retry button on error
            Button {
                visible: sailscale.lastError !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Retry")
                onClicked: sailscale.login()
            }
        }

        VerticalScrollDecorator {}
    }

    // Auto-navigate back on successful login
    Connections {
        target: sailscale
        onLoginSucceeded: {
            pageStack.pop()
        }
    }
}
