import QtQuick 2.15
import "KitFocus.js" as Focus

// A longer list of options, shown when pressed. A value that isn't among them shows nothing.
// The app must have no Shortcut for Escape with Qt.ApplicationShortcut: it would come before the list.
// Outside a KitRow, KitCard or KitDialog, set the width yourself.
KitPressable {
    id: select

    // [{ label, value }]; a value can be anything and is compared with ===
    property var options: []
    property var value
    signal chosen(var value)

    readonly property int currentIndex: options ? options.findIndex(option => option.value === value) : -1

    text: currentIndex >= 0 ? options[currentIndex].label : ""
    width: Math.min(implicitWidth, Focus.room(select))
    lowest: 40
    leftPadding: 15
    verticalPadding: 9
    accessibleRole: Accessible.ComboBox
    accessibleName: row ? row.title : ""
    // Qt has no other place for what a list shows
    accessibleDescription: [text, row ? row.help : ""].filter(words => words).join(". ")
    onClicked: {
        popup.byKeyboard = visualFocus
        popup.show(Qt.rect(0, 0, width, height))
    }
    onVisibleChanged: if (!visible) popup.close()
    onEnabledChanged: if (!enabled) popup.close()

    contentItem: Item {
        anchors.fill: parent
        implicitWidth: label.implicitWidth + arrow.implicitWidth + 8
        implicitHeight: label.implicitHeight

        KitText {
            id: label
            width: parent.width - arrow.implicitWidth - 8
            anchors.verticalCenter: parent.verticalCenter
            text: select.text
        }

        KitText {
            id: arrow
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: "\u25BE"
        }
    }

    background: Rectangle {
        anchors.fill: parent
        radius: Theme.radiusControl
        color: select.hovered || select.down ? Theme.surface2 : Theme.bg
        border.color: Theme.borderStrong

        FocusRing { visible: select.visualFocus }
    }

    KitList {
        id: popup

        property bool byKeyboard: false

        listName: "selectList"
        lines: select.options ? select.options.map(option => ({ text: option.label, value: option.value })) : []
        chosenIndex: select.currentIndex
        linePadding: select.leftPadding
        onChosen: value => select.chosen(value)
        onClosed: Focus.giveBack(select, byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }
}
