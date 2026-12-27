import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Window 2.15
import "KitFocus.js" as Focus

// What can be done with something: open it with openAt() from a "..." button, and with openAtPoint() from
// a control's menuRequested(). One for all cards or tiles, beside them and not in each: it must outlive
// the one it was opened for. Remember which one that is when opening it.
//
//     KitMenu { id: menu; entries: [{ text: "Rename", value: "rename" }]; onChosen: (value) => ... }
//
// Escape and a press outside close it. The focus is back at the control that had it before chosen(), so
// that whoever listens can open a dialog.
// The app must have no Shortcut for Escape with Qt.ApplicationShortcut: it would come before the menu.
KitList {
    id: menu

    // [{ text, value, enabled, checked, danger }], all but text and value optional. "checked", true or
    // false, makes a line one that can be on. Changes show the next time the menu opens: what is under
    // the pointer stays what it was.
    property var entries: []

    readonly property Item overlay: T.Overlay.overlay
    // What had the focus before
    property var memory: null

    // Below or above a control
    function openAt(item) {
        prepare()
        show(item.mapToItem(overlay, 0, 0, item.width, item.height))
    }

    // At a point of an item, as menuRequested() tells it
    function openAtPoint(item, x, y) {
        prepare()
        const point = item.mapToItem(overlay, x, y)
        showAt(point.x, point.y)
    }

    function prepare() {
        close()
        lines = entries
        memory = Focus.remember(overlay.Window.activeFocusItem, overlay)
    }

    parent: overlay
    listName: "menuList"
    listRole: Accessible.PopupMenu
    lineRole: Accessible.MenuItem

    onClosed: {
        const before = memory
        memory = null
        Focus.restore(before)
    }
}
