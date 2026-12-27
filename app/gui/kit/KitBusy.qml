import QtQuick 2.15
import QtQuick.Window 2.15

// Something is going on: three dots that light up in turn. Shows only while running.
// They change three times a second instead of fading, so that a slow computer that draws in software
// has next to nothing to do, and not at all while nobody can see them.
Item {
    id: busy

    property bool running: false

    property int lit: 0

    visible: running
    implicitWidth: 36
    implicitHeight: 8

    Timer {
        interval: 330
        repeat: true
        running: busy.running && busy.visible
                 && busy.Window.visibility !== Window.Hidden && busy.Window.visibility !== Window.Minimized
        onTriggered: busy.lit = (busy.lit + 1) % 3
    }

    Repeater {
        model: 3

        Rectangle {
            x: index * 14
            width: 8
            height: 8
            radius: 4
            color: Theme.accent
            opacity: index === busy.lit ? 1 : 0.35
        }
    }
}
