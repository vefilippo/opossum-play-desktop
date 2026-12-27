import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Window 2.15
import "KitFocus.js" as Focus

// The list that KitSelect and KitMenu pop up; not for screens. It has the focus while it shows and marks
// its current line. Whoever uses it gives the focus back in onClosed, which comes before chosen().
T.Popup {
    id: popup

    // [{ text, value, enabled, checked, danger }], all but text and value optional
    property var lines: []
    // The line that is chosen already, if there is such a thing: amber, and the first to be current
    property int chosenIndex: -1
    property int linePadding: 15
    property int listRole: Accessible.List
    property int lineRole: Accessible.ListItem
    property alias listName: list.objectName
    signal chosen(var value)

    readonly property int margin: 8
    readonly property int lineHeight: 38
    // Only then the texts leave room for the marks
    readonly property bool hasMarks: !!lines && lines.some(line => line.checked !== undefined)
    readonly property int markWidth: hasMarks ? 24 : 0

    // What it shows beside, or the point it shows at, in the parent's coordinates
    property rect place
    property bool atPoint: false
    // Where the parent is in the window. The list goes on whole pixels there: half ones make its words soft.
    property point origin
    readonly property real top: atPoint ? Math.max(margin, Math.min(origin.y + place.y, margin + room - height))
                                        : origin.y + (above ? place.y - height - margin : place.y + place.height + margin)
    property bool above: false
    property real room: 0

    // Below the place if the list fits there, otherwise on the side with more room
    function show(where) {
        if (!lines || !lines.length)
            return
        origin = parent.mapToItem(null, 0, 0)
        const roomBelow = parent.Window.height - origin.y - where.y - where.height - 2 * margin
        const roomAbove = origin.y + where.y - 2 * margin
        const wanted = lines.length * lineHeight + 2 * padding
        atPoint = false
        above = wanted > roomBelow && roomAbove > roomBelow
        room = Math.floor(above ? roomAbove : roomBelow)
        place = where
        openAcross(origin.x + where.x, where.width)
    }

    // Its corner at a point. It moves up as far as it must, rather than getting shorter.
    function showAt(x, y) {
        if (!lines || !lines.length)
            return
        origin = parent.mapToItem(null, 0, 0)
        atPoint = true
        room = parent.Window.height - 2 * margin
        place = Qt.rect(x, y, 0, 0)
        openAcross(origin.x + x, 0)
    }

    function openAcross(left, narrowest) {
        const widest = lines.reduce((most, line) => Math.max(most, metrics.advanceWidth(line.text)), 0)
        width = Math.min(parent.Window.width - 2 * margin,
                         Math.max(Math.ceil(narrowest), Math.ceil(widest) + markWidth + 2 * linePadding + 2 * padding + 10))
        x = Math.round(Math.max(margin, Math.min(left, parent.Window.width - margin - width))) - origin.x
        open()
    }

    function canChoose(index) {
        return index >= 0 && index < lines.length && lines[index].enabled !== false
    }

    function choose(index) {
        if (!canChoose(index))
            return
        const value = lines[index].value
        // First the focus goes back, so that whoever listens can move it on
        close()
        chosen(value)
    }

    // To the next line that can be chosen
    function step(way) {
        let index = list.currentIndex + way
        while (index >= 0 && index < lines.length && !canChoose(index))
            index += way
        if (canChoose(index))
            list.currentIndex = index
    }

    y: Math.round(top) - origin.y
    height: Math.min(Math.max(Math.ceil(list.contentHeight), list.count * lineHeight) + 2 * padding, room)
    padding: 6
    focus: true
    // Not dimmed; keeps the page from scrolling away under the list
    modal: true
    dim: false
    // Escape is handled below: this one needs the window to be active
    closePolicy: T.Popup.CloseOnPressOutside

    onOpened: {
        list.currentIndex = chosenIndex >= 0 ? chosenIndex : lines.findIndex((line, index) => canChoose(index))
        list.positionViewAtIndex(Math.max(0, list.currentIndex), ListView.Contain)
        list.forceActiveFocus(Qt.TabFocusReason)
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.surface
        border.color: Theme.borderStrong
    }

    contentItem: ListView {
        id: list
        model: popup.lines ? popup.lines.length : 0
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        highlightFollowsCurrentItem: false
        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
        Accessible.role: popup.listRole

        T.ScrollBar.vertical: KitScrollBar {}

        FontMetrics {
            id: metrics
            font.family: Theme.bodyFont
            font.pixelSize: 15
        }

        Connections {
            target: popup.visible ? popup.parent.Window.window : null
            function onWidthChanged() { popup.close() }
            function onHeightChanged() { popup.close() }
        }

        Keys.onEscapePressed: popup.close()
        Keys.onUpPressed: popup.step(-1)
        Keys.onDownPressed: popup.step(1)
        Keys.onPressed: function(event) {
            if (Focus.pressed(event))
                popup.choose(currentIndex)
        }

        delegate: KitPressable {
            id: line

            readonly property var entry: popup.lines[index]
            readonly property bool chosen: index === popup.chosenIndex
            readonly property bool danger: !!entry && entry.danger === true

            text: entry ? entry.text : ""
            enabled: !entry || entry.enabled !== false
            width: list.width - (list.T.ScrollBar.vertical.size < 1 ? 10 : 0)
            leftPadding: popup.linePadding
            verticalPadding: 8
            lowest: popup.lineHeight
            // The list has the focus and marks its current line
            activeFocusOnTab: false
            accessibleRole: popup.lineRole
            Accessible.selectable: popup.lineRole === Accessible.ListItem
            Accessible.selected: chosen
            Accessible.checkable: !!entry && entry.checked !== undefined
            Accessible.checked: !!entry && entry.checked === true
            onClicked: popup.choose(index)

            contentItem: Item {
                anchors.fill: parent
                implicitWidth: words.implicitWidth + popup.markWidth
                implicitHeight: words.implicitHeight

                KitText {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !!line.entry && line.entry.checked === true
                    text: "\u2713"
                    color: Theme.accent
                    font.weight: Font.Bold
                }

                KitText {
                    id: words
                    x: popup.markWidth
                    width: parent.width - x
                    height: parent.height
                    text: line.text
                    color: line.chosen ? Theme.accent : line.danger ? Theme.danger : Theme.text
                    font.weight: line.chosen ? Font.Bold : Font.Normal
                    // Names in Hebrew or Arabic too
                    horizontalAlignment: Text.AlignLeft
                    verticalAlignment: Text.AlignVCenter
                }
            }

            background: Rectangle {
                anchors.fill: parent
                radius: 9
                color: line.hovered || line.ListView.isCurrentItem ? Theme.surface2 : "transparent"

                FocusRing {
                    gap: -Theme.focusWidth
                    visible: line.ListView.isCurrentItem
                }
            }
        }
    }
}
