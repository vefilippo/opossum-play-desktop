import QtQuick 2.15

// Shows "checked" and asks for the other: the owner changes it
KitPressable {
    id: control

    property bool checked: false
    signal toggled(bool on)

    implicitWidth: 44
    implicitHeight: 24
    reach: 8
    accessibleRole: Accessible.CheckBox
    accessibleName: row ? row.title : ""
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onToggleAction: if (enabled) clicked()
    onClicked: toggled(!checked)

    background: Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: control.checked ? Theme.accent : Theme.bg
        border.color: control.checked ? Theme.accent : Theme.borderStrong

        Rectangle {
            objectName: "knob"
            // Fixed, so that it starts in its place instead of moving there
            x: control.checked ? 24 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 8
            color: control.checked ? Theme.onAccent : Theme.textMuted

            Behavior on x { NumberAnimation { duration: Theme.motion } }
        }

        FocusRing { visible: control.visualFocus }
    }
}
