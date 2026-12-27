import QtQuick 2.15
import "KitFocus.js" as Focus

// What the kit's controls that are pressed have in common, and what screens make their own from, such as
// cards and tiles. Space, Return and Enter act when they go down, once. The words (contentItem) and the
// shape (background, with a FocusRing that shows with visualFocus) fill their parent.
//
// With a menu: hasMenu: true; onMenuRequested: (x, y) => menu.openAtPoint(control, x, y)
KitControl {
    id: control

    property string text: ""
    property Item contentItem: null
    property Item background: null
    property int leftPadding: 0
    property int rightPadding: leftPadding
    property int verticalPadding: 0
    property int lowest: 0
    // For what is small: how far outside it can be pressed too
    property int reach: 0
    // Without it the Menu key goes on to the window, which opens Settings
    property bool hasMenu: false
    signal clicked()
    // By a right click, a long press, the Menu key or Shift+F10. The point is the pointer's, or the middle
    // when it was a key.
    signal menuRequested(real x, real y, bool byKeyboard)

    readonly property bool hovered: mouse.containsMouse
    readonly property bool down: (mouse.pressedButtons & Qt.LeftButton) !== 0 && mouse.containsMouse

    implicitWidth: contentItem ? Math.ceil(contentItem.implicitWidth) + leftPadding + rightPadding : 0
    implicitHeight: Math.max(lowest, contentItem ? Math.ceil(contentItem.implicitHeight) + 2 * verticalPadding : 0)
    accessibleName: text

    // Screen readers can ask it of a disabled control too
    Accessible.onPressAction: if (enabled) clicked()

    Keys.onPressed: function(event) {
        if (Focus.pressed(event))
            control.clicked()
        else if (Focus.isHeldEscape(event))
            event.accepted = true // still down from closing what this control opened
        else if (control.hasMenu && (event.key === Qt.Key_Menu
                                     || (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier))) {
            event.accepted = true
            if (!event.isAutoRepeat)
                control.menuRequested(control.width / 2, control.height / 2, true)
        }
    }
    Keys.onReleased: function(event) {
        event.accepted = Focus.isPress(event)
    }

    Item {
        anchors.fill: parent
        children: control.background ? [control.background] : []
    }

    Item {
        anchors.fill: parent
        anchors.leftMargin: control.leftPadding
        anchors.rightMargin: control.rightPadding
        anchors.topMargin: control.verticalPadding
        anchors.bottomMargin: control.verticalPadding
        children: control.contentItem ? [control.contentItem] : []
    }

    MouseArea {
        id: mouse

        // After a long press the page must not scroll away under the menu
        property bool held: false

        preventStealing: held
        anchors.fill: parent
        anchors.margins: -control.reach
        hoverEnabled: true
        acceptedButtons: control.hasMenu ? Qt.LeftButton | Qt.RightButton : Qt.LeftButton
        onPressed: {
            if (control.activeFocusOnTab)
                control.focusByMouse()
        }
        onClicked: function(event) {
            if (event.button === Qt.RightButton)
                askForMenu(event)
            else
                control.clicked()
        }
        onPressAndHold: function(event) {
            // Not accepted, it becomes a click when it ends
            event.accepted = control.hasMenu && event.button === Qt.LeftButton
            held = event.accepted
            if (held)
                askForMenu(event)
        }
        onReleased: held = false
        onCanceled: held = false

        function askForMenu(event) {
            control.menuRequested(event.x - control.reach, event.y - control.reach, false)
        }
    }
}
