import QtQuick 2.6
import QtTest 1.0
import "files.js" as Files

// Compiles every QML file of the app and the Settings page. Compiling
// resolves all types and properties, so an unknown type, an unknown
// property or a syntax error makes the test fail.
TestCase {
    name: "LoadQml"

    function test_load_data() {
        return Files.list.map(function (f) { return { tag: f, file: f } })
    }

    function test_load(data) {
        var component = Qt.createComponent(data.file)
        verify(component.status === Component.Ready, component.errorString())
    }
}
