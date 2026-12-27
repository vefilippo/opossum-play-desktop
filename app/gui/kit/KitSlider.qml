import QtQuick 2.15
import "KitFocus.js" as Focus

// Shows "value" and asks for another: the owner changes it. Left and Right change the value; at its
// ends they do nothing, but never leave the slider.
// Known limit: a value that a screen reader sets directly is shown, but not told with moved().
// Outside a KitRow, KitCard or KitDialog, set the width yourself.
KitControl {
    id: slider

    property real from: 0
    property real to: 1
    property real step: 0.1
    property real value: 0
    signal moved(real value)
    // From before the first moved() of a mouse press until the release
    readonly property bool dragged: mouse.held

    // The names Qt reads the range by for screen readers
    readonly property real minimumValue: from
    readonly property real maximumValue: to
    readonly property real stepSize: step

    readonly property real part: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    function moveTo(wanted) {
        const next = Math.max(from, Math.min(to, wanted))
        if (next !== value)
            moved(next)
    }

    function stepUp() {
        moveTo(Focus.toStep(value, from, step, 1))
    }

    function stepDown() {
        moveTo(Focus.toStep(value, from, step, -1))
    }

    implicitWidth: 210
    implicitHeight: 40
    width: Math.min(implicitWidth, Focus.room(slider))
    accessibleRole: Accessible.Slider
    // Screen readers can ask it of a disabled control too
    Accessible.onIncreaseAction: if (enabled) stepUp()
    Accessible.onDecreaseAction: if (enabled) stepDown()

    Keys.onLeftPressed: stepDown()
    Keys.onRightPressed: stepUp()

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 8
        radius: 4
        color: Theme.bg
        border.color: Theme.borderStrong

        Rectangle {
            width: thumb.x + thumb.width / 2
            height: parent.height
            radius: parent.radius
            color: Theme.accent
        }

        Rectangle {
            id: thumb
            x: slider.part * (parent.width - width)
            anchors.verticalCenter: parent.verticalCenter
            width: 18
            height: 18
            radius: 9
            color: Theme.text

            FocusRing { visible: slider.visualFocus }
        }
    }

    MouseArea {
        id: mouse

        // Not "pressed", which changes only after onPressed
        property bool held: false

        anchors.fill: parent
        preventStealing: true

        // The last place told in this drag: the owner may not have taken it
        property real told: NaN

        function follow(x) {
            const part = Math.max(0, Math.min(1, (x - thumb.width / 2) / (width - thumb.width)))
            const place = slider.from + part * (slider.to - slider.from)
            // The end can be less than a step away
            const next = part === 1 ? slider.to : Math.min(slider.to, Focus.toStep(place, slider.from, slider.step, 0))
            if (next === told)
                return
            told = next
            slider.moveTo(next)
        }

        onPressed: (mouse) => {
            slider.focusByMouse()
            told = NaN
            held = true
            follow(mouse.x)
        }
        onReleased: held = false
        onCanceled: held = false
        onPositionChanged: (mouse) => follow(mouse.x)
    }
}
