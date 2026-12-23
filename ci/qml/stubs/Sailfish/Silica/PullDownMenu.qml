import QtQuick 2.6

Item {
    property bool busy
    default property alias content: column.data

    Column { id: column }
}
