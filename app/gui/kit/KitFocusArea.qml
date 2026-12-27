import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Window 2.15
import "KitFocus.js" as Focus

// Put a screen's controls in one of these: the arrow keys then move between them, and the focused
// one is scrolled into view. Controllers send arrows too, and unlike Tab they don't depend on the
// macOS keyboard setting.
//
// An arrow that leads nowhere isn't accepted and goes on to the parent. For "Left goes back to the
// sidebar" give an item around the area Keys.onLeftPressed. Not the area itself: a handler there
// comes before the area's own and takes every Left. Areas can be nested.
FocusScope {
    id: area

    // What the controls scroll in, if they do
    property Flickable flickable: null

    readonly property Item origin: flickable ? flickable.contentItem : area
    readonly property Item windowFocus: Window.activeFocusItem
    property Item lastFocused: null
    // Where the focus was last: a control that hides, is disabled or is replaced loses it
    property var lastPlace: null
    // Whether the focused control was in view, and at which sizes: see keepInView()
    property bool inView: false
    property real seenHeight: 0
    property real seenContentHeight: 0

    function focusFirst() {
        return focusItem(Focus.controls(area)[0])
    }

    // With a Tab reason the control shows its focus ring
    function focusItem(item) {
        if (!item)
            return false
        Focus.give(item, Qt.TabFocusReason)
        note(item)
        return true
    }

    function move(key) {
        const items = Focus.controls(area)
        const current = items.find(item => item.activeFocus)
        if (current)
            return focusItem(Focus.next(Focus.placeOf(current, origin), items, origin, key)) || scroll(key)
        return focusItem(lastPlace ? Focus.closest(lastPlace, items, origin) : items[0]) || scroll(key)
    }

    // Text before the first control and after the last one can be reached too
    function scroll(key) {
        if (!flickable || (key !== Qt.Key_Up && key !== Qt.Key_Down))
            return false
        const step = (key === Qt.Key_Up ? -1 : 1) * flickable.height / 2
        const y = Math.max(0, Math.min(flickable.contentY + step, flickable.contentHeight - flickable.height))
        if (y === flickable.contentY)
            return false
        flickable.contentY = y
        return true
    }

    function note(item) {
        lastFocused = item
        lastPlace = Focus.placeOf(item, origin)
        reveal()
        look()
    }

    // Whether the focused control and this much above and below it are in view
    function isWhole(around) {
        const place = Focus.placeOf(lastFocused, flickable)
        return place.y >= around && place.y + place.height + around <= flickable.height
    }

    function look() {
        if (!flickable || !lastFocused)
            return
        inView = isWhole(0)
        seenHeight = flickable.height
        seenContentHeight = flickable.contentHeight
    }

    // The window or the page got another height: a control that was in view stays in view, but a page
    // that was scrolled away from it stays where it is, and so does one that still shows it with its ring
    function keepInView() {
        if (inView && lastFocused && !isWhole(Theme.focusWidth + 2))
            reveal()
        look()
    }

    // Shows the focused control whole, with the words of its row if they fit
    function reveal() {
        const item = lastFocused
        // Not after a mouse press
        if (!flickable || !item || !item.activeFocus || !Focus.isByKeyboard(item) || !Focus.contains(origin, item))
            return
        const margin = 12
        const view = flickable.height
        const row = Focus.rowOf(item)
        const place = Focus.placeOf(row && row.height + 2 * margin <= view ? row : item, origin)
        const top = place.y - margin
        const bottom = place.y + place.height + margin
        flickable.cancelFlick()
        if (bottom <= view)
            flickable.contentY = 0
        else if (top < flickable.contentY)
            flickable.contentY = top
        else if (bottom > flickable.contentY + view)
            flickable.contentY = Math.max(0, Math.min(top, bottom - view, flickable.contentHeight - view))
    }

    onWindowFocusChanged: {
        if (!windowFocus || !windowFocus.activeFocusOnTab)
            return
        if (!Focus.contains(area, windowFocus)) {
            // Coming back from another part of the screen shows the control again, but not from a
            // dialog or a list
            if (!Focus.contains(T.Overlay.overlay, windowFocus))
                lastFocused = null
        } else if (windowFocus !== lastFocused) {
            // Otherwise the program was in the background, or a dialog closed
            note(windowFocus)
        }
    }

    Keys.onPressed: function(event) {
        const arrow = event.key === Qt.Key_Left || event.key === Qt.Key_Right
                      || event.key === Qt.Key_Up || event.key === Qt.Key_Down
        // On the Mac arrows carry the keypad modifier
        if (arrow && (event.modifiers & ~Qt.KeypadModifier) === 0)
            event.accepted = move(event.key)
        else if (Focus.isHeldEscape(event))
            event.accepted = true // still down from closing a list or a dialog
    }

    Connections {
        target: area.flickable
        function onHeightChanged() { area.keepInView() }
        function onContentHeightChanged() { area.keepInView() }
        function onContentYChanged() {
            // Not when Qt moves the page to fit a new height
            if (area.flickable.height === area.seenHeight && area.flickable.contentHeight === area.seenContentHeight)
                area.look()
        }
    }
}
