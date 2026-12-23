import QtQuick 2.6

TextInput {
    property string label
    property string placeholderText
    property string description

    // Stands in for the EnterKey attached property, see check.sh
    property url enterKeyIconSource
    signal enterKeyClicked
}
