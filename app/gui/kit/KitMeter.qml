import QtQuick 2.15
import "KitFocus.js" as Focus

// Shows a level, for example of the microphone. Empty while not active. Doesn't take the focus.
// Outside a KitRow, KitCard or KitDialog, set the width yourself.
Rectangle {
    id: meter

    property real level: 0
    property bool active: false

    readonly property Item row: Focus.rowOf(meter)

    implicitWidth: 210
    implicitHeight: 8
    width: Math.min(implicitWidth, Focus.room(meter))
    radius: height / 2
    color: Theme.bg
    border.color: Theme.borderStrong
    opacity: enabled ? 1 : 0.45

    Accessible.role: Accessible.ProgressBar
    Accessible.name: row ? row.title : ""
    Accessible.description: row ? row.help : ""

    Rectangle {
        visible: meter.active && width > 0
        width: parent.width * Math.max(0, Math.min(1, meter.level))
        height: parent.height
        radius: Math.min(width, height) / 2
        color: Theme.accent
    }
}
