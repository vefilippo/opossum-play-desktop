import QtQuick 2.15
import "KitFocus.js" as Focus

// Outside a KitRow, KitCard or KitDialog, set the width yourself.
KitPressable {
    id: button

    property bool primary: false
    property bool danger: false

    readonly property color tone: danger ? Theme.danger : Theme.accent

    width: Math.min(implicitWidth, Focus.room(button))
    lowest: 40
    leftPadding: 17
    verticalPadding: 9

    contentItem: KitText {
        anchors.fill: parent
        text: button.text
        color: button.primary ? Theme.onAccent : button.danger ? Theme.danger : Theme.text
        font.pixelSize: 14
        font.weight: Font.Bold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        anchors.fill: parent
        // Fully round on one line, not a balloon on several
        radius: Math.min(height / 2, 24)
        color: button.primary ? (button.down ? Qt.darker(button.tone, 1.2) : button.hovered ? Qt.lighter(button.tone, 1.1) : button.tone)
                              : (button.down || button.hovered ? Theme.surface2 : "transparent")
        border.width: button.primary ? 0 : 1
        border.color: button.danger ? Theme.danger : Theme.borderStrong

        FocusRing { visible: button.visualFocus }
    }
}
