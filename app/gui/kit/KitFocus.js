.pragma library

// How keys and focus behave in the kit. Screens use KitFocusArea and the
// takeFocus() of a control, not this file.

function isPress(event) {
    return event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter
}

// For Keys.onPressed: true when a key that presses the control goes down. Takes the event, also while
// the key is held: Qt would press again on every repeat.
function pressed(event) {
    if (!isPress(event))
        return false
    event.accepted = true
    return !event.isAutoRepeat
}

function isHeldEscape(event) {
    return event.key === Qt.Key_Escape && event.isAutoRepeat
}

// The reason decides whether the control shows its ring and whether the page scrolls to it. Set before,
// for whoever reads it while the focus moves, and after, because Qt leaves the old one on an item that
// it has just given the focus back to.
function give(item, reason) {
    if (item.focusReason !== undefined)
        item.focusReason = reason
    item.forceActiveFocus(reason)
    if (item.focusReason !== undefined)
        item.focusReason = reason
    note(item)
}

// While another program is active, no item of a window has the active focus, and QML can't ask which one
// gets it back. So what had it last, or was given it since, is noted here, one for each window. The
// dialogs note every change, and give() notes its own: what moves the focus in the background has to use
// it, or takeFocus().
const noted = []

function topOf(item) {
    while (item.parent)
        item = item.parent
    return item
}

function note(item) {
    const top = topOf(item)
    const known = noted.find(one => one.top === top)
    if (known && known.around[0] === item)
        return
    const others = noted.filter(one => one.top !== top && one.top && one.top.parent !== undefined)
    noted.splice(0, noted.length, { top: top, around: surroundings(item) }, ...others)
}

function surroundings(item) {
    const around = []
    for (let p = item; p; p = p.parent)
        around.push(p)
    return around
}

// Reads the reason and not visualFocus, which can still be the old one while the focus moves
function isByKeyboard(item) {
    return [Qt.TabFocusReason, Qt.BacktabFocusReason, Qt.ShortcutFocusReason].includes(item.focusReason)
}

// To the control that opened a list, or what is around it if that is hidden or disabled
function giveBack(opener, reason) {
    let target = opener && opener.parent ? opener : null
    while (target && !(target.visible && target.enabled))
        target = target.parent
    // Else its surroundings would hand the focus on to it
    if (opener && target !== opener)
        opener.focus = false
    if (target)
        give(target, reason)
}

// Before a dialog or a menu opens: what has the focus, for restore(). "inWindow" is any item of the
// window, which tells where to look when nothing has it. What had the focus and any of what is around it
// can be deleted meanwhile, so everything up to the window's own item is kept.
function remember(item, inWindow) {
    if (!item) {
        const top = topOf(inWindow)
        const known = noted.find(one => one.top === top)
        if (!known)
            return null
        if (!contains(top, known.around[0]))
            return { around: known.around, reason: Qt.TabFocusReason }
        item = known.around[0]
    }
    return {
        around: surroundings(item),
        // A KitFocusArea has the focus itself when it lost its control: whether that had a ring isn't known
        reason: item && (isByKeyboard(item) || item.lastPlace) ? Qt.TabFocusReason : Qt.OtherFocusReason
    }
}

// After it closed: back to what had the focus, or if that is gone, to the control nearest to where it was
function restore(memory) {
    const around = memory ? memory.around : []
    const top = around[around.length - 1]
    // Something deleted stays a while, but not in the window
    const target = around.find(item => contains(top, item))
    if (!target)
        return
    if (target === around[0] && !target.lastPlace) {
        giveBack(target, memory.reason)
        return
    }
    for (let p = target; p; p = p.parent) {
        const near = p.lastPlace ? closest(p.lastPlace, controls(p), p.origin) : null
        if (near) {
            give(near, memory.reason)
            return
        }
    }
    giveBack(target, memory.reason)
}

// The KitRow a control is in, or null
function rowOf(item) {
    for (let p = item.parent; p; p = p.parent) {
        if (p.isKitRow)
            return p
    }
    return null
}

// How wide a control can be: as the KitRow, KitCard or KitDialog it is in
function room(item) {
    for (let p = item.parent; p; p = p.parent) {
        if (p.controlRoom !== undefined)
            return p.controlRoom
    }
    return Infinity
}

// From one step to the next, counted from "from", without the errors of adding fractions.
// Direction 0 is the step nearest to the value.
function toStep(value, from, step, direction) {
    const steps = (value - from) / step
    const count = direction > 0 ? Math.floor(steps + 1e-6) + 1 : direction < 0 ? Math.ceil(steps - 1e-6) - 1 : Math.round(steps)
    return Number((from + count * step).toPrecision(12))
}

function contains(ancestor, item) {
    for (let p = item; p; p = p.parent) {
        if (p === ancestor)
            return true
    }
    return false
}

// Everything inside root that can take the focus now, in reading order
function controls(root) {
    let found = []
    for (let i = 0; i < root.children.length; i++) {
        const child = root.children[i]
        if (child.visible && child.enabled)
            found = found.concat(child.activeFocusOnTab ? [child] : controls(child))
    }
    return found
}

// The width of the visible items side by side
function widthInARow(items, spacing) {
    let width = 0
    for (let i = 0; i < items.length; i++) {
        if (items[i].visible && items[i].implicitWidth > 0)
            width += (width > 0 ? spacing : 0) + Math.ceil(items[i].implicitWidth)
    }
    return width
}

function placeOf(item, origin) {
    return item.mapToItem(origin, 0, 0, item.width, item.height)
}

const middleX = place => place.x + place.width / 2
const middleY = place => place.y + place.height / 2
const holdsY = (place, y) => y > place.y && y < place.y + place.height
const sameLine = (a, b) => holdsY(a, middleY(b)) || holdsY(b, middleY(a))

function least(list, distance) {
    return list.length ? list.reduce((best, one) => distance(one) < distance(best) ? one : best) : null
}

// The control an arrow leads to from a place, or null
function next(from, items, origin, key) {
    const all = items.map(item => ({ item: item, place: placeOf(item, origin) }))
    let best
    if (key === Qt.Key_Left || key === Qt.Key_Right) {
        const way = key === Qt.Key_Left ? -1 : 1
        const distance = one => way * (middleX(one.place) - middleX(from))
        best = least(all.filter(one => sameLine(one.place, from) && distance(one) > 0), distance)
    } else {
        const up = key === Qt.Key_Up
        const ahead = all.filter(one => up ? middleY(one.place) < from.y : middleY(one.place) > from.y + from.height)
        const first = least(ahead, one => up ? -(one.place.y + one.place.height) : one.place.y)
        best = first && least(ahead.filter(one => sameLine(one.place, first.place)),
                              one => Math.abs(middleX(one.place) - middleX(from)))
    }
    return best ? best.item : null
}

// The control nearest to a place, lines before columns
function closest(place, items, origin) {
    return least(items, item => {
        const other = placeOf(item, origin)
        return 1000 * Math.abs(middleY(other) - middleY(place)) + Math.abs(middleX(other) - middleX(place))
    })
}
