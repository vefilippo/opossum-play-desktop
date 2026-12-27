import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "KitFocus.js" as Focus

// Text to type. Unlike the other controls it changes its own "text": read it, or bind it anew.
// Outside a KitRow, KitCard or KitDialog, set the width yourself.
T.TextField {
    id: field

    property string placeholder: ""
    property bool password: false
    readonly property bool acceptable: acceptableInput

    readonly property Item row: Focus.rowOf(field)

    implicitWidth: 240
    implicitHeight: Math.max(40, Math.ceil(contentHeight + topPadding + bottomPadding))
    width: Math.min(implicitWidth, Focus.room(field))
    leftPadding: 15
    rightPadding: 15
    topPadding: 9
    bottomPadding: 9
    verticalAlignment: TextInput.AlignVCenter
    echoMode: password ? TextInput.Password : TextInput.Normal
    selectByMouse: true
    opacity: enabled ? 1 : 0.45
    z: activeFocus ? 1 : 0

    color: Theme.text
    selectionColor: Theme.accent
    selectedTextColor: Theme.onAccent
    font.family: Theme.bodyFont
    font.pixelSize: 15

    // Return held down from opening the dialog this field is in doesn't answer it
    Keys.onPressed: function(event) {
        event.accepted = event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
    }

    Accessible.name: row ? row.title : placeholder
    Accessible.description: row ? row.help : ""
    // Not drawn by the template. Qt overwrites the description with it when a screen reader starts.
    placeholderText: row ? row.help : ""

    KitText {
        x: field.leftPadding
        width: field.width - field.leftPadding - field.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        visible: !field.text && !field.preeditText
        text: field.placeholder
        color: Theme.textMuted
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.bg
        border.color: Theme.borderStrong

        FocusRing { visible: field.activeFocus }
    }
}
