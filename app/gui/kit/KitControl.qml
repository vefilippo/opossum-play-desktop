import QtQuick 2.15
import QtQuick.Window 2.15
import "KitFocus.js" as Focus

// What the kit's controls have in common; screens don't make one themselves. Not a T.Control: on Qt 5
// those tell screen readers the role of their C++ type, whatever Accessible.role says.
Item {
    id: control

    property int accessibleRole: Accessible.Button
    property string accessibleName: row ? row.title : ""
    property string accessibleDescription: row ? row.help : ""

    // As in Qt's controls: the ring shows unless a mouse press gave the focus. Whoever gives it for
    // another reason uses takeFocus().
    property int focusReason: Qt.TabFocusReason
    readonly property bool visualFocus: activeFocus && focusReason === Qt.TabFocusReason

    readonly property Item row: Focus.rowOf(control)
    readonly property Item windowFocus: Window.activeFocusItem

    // Also for screens, to give the focus back as it was: pass the focusReason of that time
    function takeFocus(reason) {
        Focus.give(control, reason)
    }

    function focusByMouse() {
        takeFocus(Qt.MouseFocusReason)
    }

    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.45
    // The ring reaches over the neighbours
    z: visualFocus ? 1 : 0

    Accessible.role: accessibleRole
    Accessible.name: accessibleName
    Accessible.description: accessibleDescription
    Accessible.focusable: activeFocusOnTab

    // Nothing has the focus while the program is in the background
    onWindowFocusChanged: {
        if (windowFocus && windowFocus !== control)
            focusReason = Qt.TabFocusReason
    }
}
