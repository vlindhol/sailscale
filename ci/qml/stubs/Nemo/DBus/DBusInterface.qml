import QtQuick 2.6

QtObject {
    property int bus
    property string service
    property string path
    property string iface
    property bool signalsEnabled

    function call(method, args, callback, errorCallback) {}
    function typedCall(method, args, callback, errorCallback) {}
    function getProperty(name) {}
}
