/*
 * QRCodeImage - QML wrapper for QR code generation
 *
 * Uses the qrcode-svg library to generate QR codes as SVG data URIs.
 * Based on the approach from KDAB: https://www.kdab.com/incredibly-simple-qr-generation-in-qml/
 */

import QtQuick 2.6
import "lib/qrcode.js" as QrSvg

QtObject {
    id: root

    required property string content
    property int padding: 4
    property int size: 256
    property string color: "black"
    property string background: "white"
    property string ecl: "M"  // Error correction level: L, M, Q, H
    property bool join: true  // Join paths for crisp rendering

    property string svgString: ""
    property string sourceUrl: (svgString === "") ? "" : ("data:image/svg+xml;utf8," + svgString)

    function createSvgString() {
        if (root.content === "") {
            root.svgString = "";
            return;
        }

        try {
            root.svgString = new QrSvg.QRCode({
                content: root.content,
                padding: root.padding,
                width: root.size,
                height: root.size,
                color: root.color,
                background: root.background,
                ecl: root.ecl,
                join: root.join,
                pretty: false
            }).svg();
        } catch (e) {
            console.warn("QR code generation failed:", e);
            root.svgString = "";
        }
    }

    onContentChanged: createSvgString()
    Component.onCompleted: createSvgString()
}
