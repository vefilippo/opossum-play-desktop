import QtQuick 2.15

// The menu during a stream. THROWAWAY: part of the Opossum Play trial.
// Sizes are worked out from fixed heights, without layouts, so the window gets its final size at once.
Item {
    id: menu

    // Set by TrialMenuWindow: the room there is inside the stream
    property int availableWidth: 900
    property int availableHeight: 600

    property bool expanded: false
    property string focusedItem: "microphone"

    // Shown in the menu, set from outside
    property string gameName: ""
    property string pcName: ""
    property string microphoneState: "On"
    property string mouseState: "For games"
    property string fullscreenState: "On"
    property string statsState: "Off"

    signal actionChosen(string action)
    signal closeRequested()

    readonly property color surface: "#2A172A"
    readonly property color surface2: "#3B1F3A"
    readonly property color line: "#55354F"
    readonly property color lineStrong: "#8E7A88"
    readonly property color ink: "#FBF4E9"
    readonly property color inkMuted: "#C4B2BD"
    readonly property color accent: "#F2A33A"
    readonly property color inkOnAccent: "#1D0F1D"
    readonly property string headingFont: "Bricolage Grotesque"
    readonly property string textFont: "Figtree"

    readonly property int pad: 18
    readonly property int gap: 10
    readonly property int innerWidth: width - 2 * pad
    readonly property int headHeight: 44
    readonly property int tilesTop: pad + headHeight + 14
    readonly property int tileHeight: 67
    readonly property var tileNames: ["microphone", "mouse", "fullscreen", "stats", "more"]
    readonly property int columns: Math.max(1, Math.min(tileNames.length, Math.floor((innerWidth + gap) / (150 + gap))))
    readonly property int tileRows: Math.ceil(tileNames.length / columns)
    readonly property real tileWidth: (innerWidth - (columns - 1) * gap) / columns
    readonly property int tilesBottom: tilesTop + tileRows * (tileHeight + gap) - gap
    readonly property bool narrow: innerWidth < 700
    readonly property int rowHeight: 32
    readonly property int sectionHead: 28
    readonly property int moreTop: tilesBottom + 33
    readonly property int contentHeight: (expanded ? moreTop + sectionHead + 4 * rowHeight : tilesBottom) + pad

    // Where Down from the header and Up from the expanded part go back to
    property string lastTile: "microphone"
    // The button that was pressed here and will act when it is let go. Acting on the release keeps that
    // release from reaching the game, and a release that began before the menu opened does nothing.
    property int armedKey: 0

    width: Math.min(900, availableWidth)
    height: Math.min(contentHeight, availableHeight)
    focus: true

    onFocusedItemChanged: {
        if (tileNames.indexOf(focusedItem) >= 0) {
            lastTile = focusedItem
        }
    }

    function reset() {
        expanded = false
        focusedItem = "microphone"
        armedKey = 0
    }

    function titleOf(name) {
        switch (name) {
        case "microphone": return "Microphone"
        case "mouse": return "Mouse"
        case "fullscreen": return "Full screen"
        case "stats": return "Stats"
        default: return expanded ? "Less \u25BE" : "More \u25B4"
        }
    }

    function stateOf(name) {
        switch (name) {
        case "microphone": return microphoneState
        case "mouse": return mouseState
        case "fullscreen": return fullscreenState
        case "stats": return statsState
        default: return expanded ? "Back to one row" : "Clipboard, PC\u2026"
        }
    }

    function choose(name) {
        if (name !== "more") {
            actionChosen(name)
        } else if (expanded) {
            collapse()
        } else {
            expanded = true
        }
    }

    function collapse() {
        if (focusedItem.indexOf("clipboard_") === 0) {
            focusedItem = "more"
        }
        expanded = false
    }

    function back() {
        if (expanded) {
            collapse()
        } else {
            closeRequested()
        }
    }

    function moveSideways(step) {
        var next = tileNames.indexOf(focusedItem) + step
        if (tileNames.indexOf(focusedItem) >= 0 && next >= 0 && next < tileNames.length) {
            focusedItem = tileNames[next]
        }
    }

    function moveUp() {
        var tile = tileNames.indexOf(focusedItem)
        if (tile >= columns) {
            focusedItem = tileNames[tile - columns]
        } else if (tile >= 0) {
            focusedItem = "leave"
        } else if (focusedItem === "clipboard_upload") {
            focusedItem = "clipboard_fetch"
        } else if (focusedItem === "clipboard_fetch") {
            focusedItem = lastTile
        }
    }

    function moveDown() {
        var tile = tileNames.indexOf(focusedItem)
        if (focusedItem === "leave") {
            focusedItem = lastTile
        } else if (tile >= 0 && Math.floor(tile / columns) < tileRows - 1) {
            focusedItem = tileNames[Math.min(tile + columns, tileNames.length - 1)]
        } else if (tile >= 0 && expanded) {
            focusedItem = "clipboard_fetch"
        } else if (focusedItem === "clipboard_fetch") {
            focusedItem = "clipboard_upload"
        }
    }

    // Middle of the focused item, from the top of the content
    function focusCentre() {
        var tile = tileNames.indexOf(focusedItem)
        if (tile >= 0) {
            return tilesTop + Math.floor(tile / columns) * (tileHeight + gap) + tileHeight / 2
        }
        if (focusedItem === "leave") {
            return pad + headHeight / 2
        }
        return moreTop + sectionHead + (focusedItem === "clipboard_fetch" ? 0.5 : 1.5) * rowHeight
    }

    Keys.onPressed: function(event) {
        event.accepted = true
        switch (event.key) {
        case Qt.Key_Left:
            armedKey = 0
            moveSideways(-1)
            break
        case Qt.Key_Right:
            armedKey = 0
            moveSideways(1)
            break
        case Qt.Key_Up:
            armedKey = 0
            moveUp()
            break
        case Qt.Key_Down:
            armedKey = 0
            moveDown()
            break
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
        case Qt.Key_Escape:
            if (!event.isAutoRepeat) {
                armedKey = event.key
            }
            break
        }
    }

    Keys.onReleased: function(event) {
        event.accepted = true
        if (event.isAutoRepeat || event.key !== armedKey) {
            return
        }
        armedKey = 0
        if (event.key === Qt.Key_Escape) {
            back()
        } else {
            choose(focusedItem)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: 20
        color: menu.surface
        border.width: 1
        border.color: menu.line
    }

    Item {
        anchors.fill: parent
        clip: menu.contentHeight > menu.height

        Item {
            width: parent.width
            height: menu.contentHeight
            // When the stream is too low for the whole menu, the focused item is kept in sight
            y: -Math.max(0, Math.min(menu.contentHeight - menu.height, menu.focusCentre() - menu.height / 2))

            Item {
                x: menu.pad
                y: menu.pad
                width: menu.innerWidth
                height: menu.headHeight

                Text {
                    width: Math.max(0, (quitButton.visible ? quitButton.x : leaveButton.x) - menu.gap)
                    text: menu.gameName
                    color: menu.ink
                    elide: Text.ElideRight
                    font.family: menu.headingFont
                    font.pixelSize: 22
                    font.weight: Font.ExtraBold
                    font.letterSpacing: -0.44
                }

                Rectangle {
                    y: 30
                    width: 9
                    height: 9
                    radius: 4.5
                    color: menu.accent
                    visible: menu.pcName !== ""
                }

                Text {
                    x: 16
                    y: 26
                    width: Math.max(0, (quitButton.visible ? quitButton.x : leaveButton.x) - menu.gap - x)
                    text: menu.pcName
                    color: menu.inkMuted
                    elide: Text.ElideRight
                    font.family: menu.textFont
                    font.pixelSize: 14
                }

                // Drawn only: quitting isn't part of the trial
                Rectangle {
                    id: quitButton
                    anchors.right: leaveButton.left
                    anchors.rightMargin: menu.gap
                    anchors.verticalCenter: parent.verticalCenter
                    width: quitText.implicitWidth + 34
                    height: 40
                    radius: 20
                    color: menu.surface
                    border.width: 1
                    border.color: menu.lineStrong
                    visible: menu.expanded

                    Text {
                        id: quitText
                        anchors.centerIn: parent
                        text: "Quit game and close"
                        color: menu.ink
                        font.family: menu.textFont
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }
                }

                Rectangle {
                    id: leaveButton
                    objectName: "leave"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: leaveText.implicitWidth + 34
                    height: 40
                    radius: 20
                    color: menu.accent

                    // The button is amber itself, so its outline stands off by 3 px to be seen
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -6
                        radius: 26
                        color: "transparent"
                        border.width: 3
                        border.color: menu.accent
                        visible: menu.focusedItem === "leave"
                    }

                    Text {
                        id: leaveText
                        anchors.centerIn: parent
                        text: "Leave session"
                        color: menu.inkOnAccent
                        font.family: menu.textFont
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }

                    MouseArea {
                        anchors.fill: parent
                        onPressed: menu.focusedItem = "leave"
                        onClicked: menu.choose("leave")
                    }
                }
            }

            Repeater {
                model: menu.tileNames

                Rectangle {
                    objectName: modelData
                    x: menu.pad + Math.round((index % menu.columns) * (menu.tileWidth + menu.gap))
                    y: menu.tilesTop + Math.floor(index / menu.columns) * (menu.tileHeight + menu.gap)
                    width: Math.round(menu.tileWidth)
                    height: menu.tileHeight
                    radius: 14
                    color: menu.surface2

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 17
                        color: "transparent"
                        border.width: 3
                        border.color: menu.accent
                        visible: menu.focusedItem === modelData
                    }

                    Text {
                        x: 14
                        y: 12
                        width: parent.width - 28
                        text: menu.titleOf(modelData)
                        color: menu.ink
                        elide: Text.ElideRight
                        font.family: menu.textFont
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }

                    Text {
                        objectName: "state"
                        x: 14
                        y: 35
                        width: parent.width - 28
                        text: menu.stateOf(modelData)
                        color: menu.inkMuted
                        elide: Text.ElideRight
                        font.family: menu.textFont
                        font.pixelSize: 14
                    }

                    MouseArea {
                        anchors.fill: parent
                        onPressed: menu.focusedItem = modelData
                        onClicked: menu.choose(modelData)
                    }
                }
            }

            Item {
                id: more
                x: menu.pad
                y: menu.moreTop
                width: menu.innerWidth
                height: menu.sectionHead + 4 * menu.rowHeight
                visible: menu.expanded

                readonly property int gap: 22
                // The shortcut column is the widest, more so when there is little room
                readonly property real wide: menu.narrow ? 1.3 : 1.15
                readonly property int columnWidth: (width - 2 * gap) / (2 + wide)
                readonly property int lastX: 2 * (columnWidth + gap)

                Rectangle {
                    y: -17
                    width: parent.width
                    height: 1
                    color: menu.line
                }

                Repeater {
                    id: headings
                    model: ["Clipboard", "PC commands", "Shortcuts"]

                    Text {
                        x: index * (more.columnWidth + more.gap)
                        text: modelData
                        color: menu.ink
                        font.family: menu.headingFont
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                }

                Text {
                    x: more.lastX + (headings.count === 3 ? headings.itemAt(2).implicitWidth : 0) + 8
                    y: 2
                    width: parent.width - x
                    text: "Ctrl+Alt+Shift +"
                    color: menu.inkMuted
                    elide: Text.ElideRight
                    font.family: menu.textFont
                    font.pixelSize: 14
                }

                Repeater {
                    model: [
                        { name: "clipboard_fetch", title: "Copy from the PC" },
                        { name: "clipboard_upload", title: "Send mine to the PC" }
                    ]

                    Item {
                        objectName: modelData.name
                        y: menu.sectionHead + index * menu.rowHeight
                        // Part of the gap too, for a font that is wider
                        width: more.columnWidth + 8
                        height: menu.rowHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.leftMargin: -11
                            anchors.rightMargin: -3
                            anchors.topMargin: -3
                            anchors.bottomMargin: -3
                            radius: 10
                            color: "transparent"
                            border.width: 3
                            border.color: menu.accent
                            visible: menu.focusedItem === modelData.name
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            text: modelData.title
                            color: menu.ink
                            elide: Text.ElideRight
                            font.family: menu.textFont
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }

                        MouseArea {
                            anchors.fill: parent
                            onPressed: menu.focusedItem = modelData.name
                            onClicked: menu.choose(modelData.name)
                        }
                    }
                }

                // Drawn only: the PC's real commands aren't part of the trial
                Repeater {
                    model: ["Restart the PC", "Night mode"]

                    Text {
                        x: more.columnWidth + more.gap
                        y: menu.sectionHead + index * menu.rowHeight
                        width: more.columnWidth
                        height: menu.rowHeight
                        verticalAlignment: Text.AlignVCenter
                        text: modelData
                        color: menu.ink
                        elide: Text.ElideRight
                        font.family: menu.textFont
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }
                }

                Text {
                    x: more.columnWidth + more.gap
                    y: menu.sectionHead + 2 * menu.rowHeight
                    width: more.columnWidth
                    text: "Set up in Apollo on this PC"
                    color: menu.inkMuted
                    wrapMode: Text.WordWrap
                    font.family: menu.textFont
                    font.pixelSize: 14
                }

                Repeater {
                    model: [
                        { title: "Mute microphone", key: "K" },
                        { title: "Paste my text", key: "V" },
                        { title: "Release mouse and keys", key: "Z" },
                        { title: "Leave session", key: "Q" }
                    ]

                    Item {
                        x: more.lastX
                        y: menu.sectionHead + index * menu.rowHeight
                        width: more.width - x
                        height: menu.rowHeight

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 20
                            text: modelData.title
                            color: menu.ink
                            elide: Text.ElideRight
                            font.family: menu.textFont
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }

                        Text {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.key
                            color: menu.inkMuted
                            font.family: menu.textFont
                            font.pixelSize: 15
                        }
                    }
                }
            }
        }
    }
}
