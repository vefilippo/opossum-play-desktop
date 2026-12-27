import QtQuick 2.15

// Stands in for CredentialFileDialog.qml: shows nothing, and the test answers. Not shipped.
QtObject {
    property bool saving: true
    property url file
    property var parentWindow
    // "save " or "open " for each open()
    property string opened
    property bool visible: false

    signal accepted()
    signal rejected()

    onAccepted: visible = false
    onRejected: visible = false

    function open() {
        opened += saving ? "save " : "open "
        visible = true
    }
}
