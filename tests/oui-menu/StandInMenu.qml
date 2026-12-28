import QtQuick 2.15

// Stands in for StreamMenu.qml in tst_window: what the window relies on, and little else
Item {
    id: menu

    // Set by the window: the room there is inside the stream
    property int availableWidth: 900
    property int availableHeight: 600

    readonly property var names: ["microphone", "mouse", "fullscreen"]
    property int index: 0
    readonly property string current: names[index]
    property bool expanded: false
    // The key that was pressed here and will act when it is let go
    property int armedKey: 0

    signal closeRequested()

    function reset() {
        index = 0
        expanded = false
        armedKey = 0
    }

    width: Math.min(900, availableWidth)
    height: Math.min(expanded ? 400 : 160, availableHeight)
    focus: true

    Keys.onPressed: function(event) {
        event.accepted = true
        if (event.key === Qt.Key_Left) {
            index = Math.max(0, index - 1)
        } else if (event.key === Qt.Key_Right) {
            index = Math.min(names.length - 1, index + 1)
        } else if (!event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Escape)) {
            armedKey = event.key
        }
    }

    Keys.onReleased: function(event) {
        event.accepted = true
        if (event.isAutoRepeat || event.key !== armedKey) {
            return
        }
        armedKey = 0
        if (event.key === Qt.Key_Return) {
            menuState.actionChosen(current, -1)
        } else if (expanded) {
            expanded = false
        } else {
            closeRequested()
        }
    }
}
