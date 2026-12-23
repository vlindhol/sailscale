import QtQuick 2.6

Item {
    property int allowedOrientations
    property int status
    property bool canAccept: true
    signal accepted
    signal rejected
    function accept() {}
    function reject() {}
}
