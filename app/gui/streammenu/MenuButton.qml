import QtQuick 2.15
import "qrc:/gui/kit"

// A button of the stream menu: looks like KitButton, but its ring follows the menu's "current", not
// the keyboard focus, and choosing it is up to the menu.
Item {
    id: button

    property Item menu: null
    property string text: ""
    property bool primary: false
    property bool danger: false
    property bool canAct: true
    // What StreamMenuState.actionChosen says when it is chosen, if the menu doesn't handle it itself
    property string action: ""

    readonly property bool isMenuItem: true
    readonly property bool isCurrent: menu !== null && menu.current === objectName
    readonly property color tone: danger ? Theme.danger : Theme.accent

    implicitWidth: Math.ceil(label.implicitWidth) + 34
    implicitHeight: 40
    width: implicitWidth
    height: implicitHeight

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: menu.choose(button)

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: button.primary ? (mouse.pressed ? Qt.darker(button.tone, 1.2) : mouse.containsMouse ? Qt.lighter(button.tone, 1.1) : button.tone)
                              : (mouse.pressed || mouse.containsMouse ? Theme.surface2 : "transparent")
        border.width: button.primary ? 0 : 1
        border.color: button.danger ? Theme.danger : Theme.borderStrong

        FocusRing { visible: button.isCurrent }
    }

    KitText {
        id: label
        anchors.centerIn: parent
        text: button.text
        color: button.primary ? Theme.onAccent : button.danger ? Theme.danger : Theme.text
        font.pixelSize: 14
        font.weight: Font.Bold
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onPressed: button.menu.touch(button)
        onClicked: button.menu.choose(button)
    }
}
