import QtQuick 2.15

import StreamMenuState 1.0

import "qrc:/gui/kit"
import "qrc:/gui/kit/KitFocus.js" as Focus

// The menu over a running stream. It reads the context property "menuState" (StreamMenuState) and
// says what was chosen with menuState.actionChosen. It opens as one row; "More" makes it taller, and
// whoever shows it keeps its bottom edge in place, so it grows upwards.
//
// The keys act on "current", the objectName of an item, which shows the ring whether the window has the
// keyboard or not. Return, Enter, Space and Escape act when let go, and only after the menu saw them go
// down: a key held while the menu opened does nothing.
//
// Sizes follow from the words and fixed numbers, without positioners, so that the menu has its final size
// as soon as it is made or changed.
Item {
    id: streamMenu

    // The room there is over the stream
    property int availableWidth: 900
    property int availableHeight: 600

    property bool expanded: false
    // "", "quit" or "command"
    property string question: ""
    property string current: "tile-microphone"

    signal closeRequested()

    // One row, Microphone current
    function reset() {
        question = ""
        expanded = false
        current = "tile-microphone"
        armedKey = 0
    }

    // The item that asked the question, and the command it is about
    property string asker: ""
    property int questionIndex: -1
    property string questionName: ""
    // The key that went down here and acts when it is let go
    property int armedKey: 0

    readonly property int pad: 18
    readonly property int gap: 10
    readonly property int innerWidth: width - 2 * pad

    // As many tiles on a row as fit, each as wide as the widest needs
    readonly property var tiles: [microphoneTile, mouseTile, fullScreenTile, statsTile, moreTile]
    readonly property real widestTile: Math.max(130, microphoneTile.implicitWidth, mouseTile.implicitWidth,
                                                fullScreenTile.implicitWidth, statsTile.implicitWidth, moreTile.implicitWidth)
    readonly property int mostColumns: Math.max(1, Math.min(tiles.length, Math.floor((innerWidth + gap) / (widestTile + gap))))
    // Rows as full as each other: 3 and 2 rather than 4 and 1
    readonly property int columns: Math.ceil(tiles.length / Math.ceil(tiles.length / mostColumns))
    readonly property real tileWidth: (innerWidth - (columns - 1) * gap) / columns
    readonly property real tileHeight: Math.max(microphoneTile.implicitHeight, mouseTile.implicitHeight,
                                                fullScreenTile.implicitHeight, statsTile.implicitHeight, moreTile.implicitHeight)
    readonly property real tilesTop: header.y + header.height + 14
    readonly property real tilesBottom: tilesTop + Math.ceil(tiles.length / columns) * (tileHeight + gap) - gap
    // The expanded part or the question, under a line
    readonly property real lowerTop: tilesBottom + 33
    readonly property real lowerHeight: question !== "" ? questionBox.height : expanded ? more.height : 0
    readonly property real contentHeight: Math.ceil((lowerHeight > 0 ? lowerTop + lowerHeight : tilesBottom) + pad)

    width: Math.min(900, availableWidth)
    height: Math.min(contentHeight, availableHeight)
    focus: true

    function tileX(index) {
        return pad + Math.round((index % columns) * (tileWidth + gap))
    }

    function tileY(index) {
        return tilesTop + Math.floor(index / columns) * (tileHeight + gap)
    }

    // Under the item before it in its parent, for what has to be placed before a frame is drawn
    function below(item, spacing) {
        const kids = item.parent ? item.parent.children : []
        let before = null
        for (let i = 0; i < kids.length && kids[i] !== item; i++) {
            if (kids[i].height > 0)
                before = kids[i]
        }
        return before ? before.y + before.height + spacing : 0
    }

    function bottomOf(box) {
        let bottom = 0
        for (let i = 0; i < box.children.length; i++) {
            const kid = box.children[i]
            if (kid.height > 0)
                bottom = Math.max(bottom, kid.y + kid.height)
        }
        return Math.ceil(bottom)
    }

    function microphoneWords(state) {
        switch (state) {
        case StreamMenuState.MicOn: return qsTr("On", "microphone")
        case StreamMenuState.MicMuted: return qsTr("Muted")
        case StreamMenuState.MicOffInSettings: return qsTr("Off in Settings")
        default: return qsTr("Not accepted by the PC")
        }
    }

    function clipboardWords(state) {
        switch (state) {
        case StreamMenuState.ClipAllowed: return ""
        case StreamMenuState.ClipNotAllowed: return qsTr("Not allowed by this PC")
        default: return qsTr("Off in Settings")
        }
    }

    // What the keys can reach now: in the question while there is one
    function items() {
        const found = []
        collect(question !== "" ? questionBox : flick.contentItem, found)
        return found
    }

    function collect(root, found) {
        for (let i = 0; i < root.children.length; i++) {
            const child = root.children[i]
            if (!child.visible)
                continue
            if (child.isMenuItem)
                found.push(child)
            else
                collect(child, found)
        }
    }

    function itemNamed(name) {
        const all = items()
        for (let i = 0; i < all.length; i++) {
            if (all[i].objectName === name)
                return all[i]
        }
        return null
    }

    function move(key) {
        const from = itemNamed(current)
        if (!from) {
            current = question !== "" ? "question-no" : "tile-microphone"
            return
        }
        const next = Focus.next(Focus.placeOf(from, streamMenu), items(), streamMenu, key)
        if (next)
            current = next.objectName
    }

    // A mouse press: it becomes current, if the keys could reach it
    function touch(item) {
        if (items().indexOf(item) >= 0)
            current = item.objectName
    }

    function choose(item) {
        if (items().indexOf(item) < 0 || !item.canAct)
            return
        const name = item.objectName
        if (name === "tile-more") {
            if (expanded)
                collapse()
            else
                expanded = true
        } else if (name === "quit") {
            ask("quit", -1, "")
        } else if (name.indexOf("command-") === 0) {
            ask("command", item.commandIndex, item.title)
        } else if (name === "question-yes") {
            answer()
        } else if (name === "question-no") {
            closeQuestion()
        } else {
            menuState.actionChosen(item.action, -1)
        }
    }

    function ask(kind, index, name) {
        asker = current
        questionIndex = index
        questionName = name
        question = kind
        current = "question-no"
    }

    function answer() {
        const kind = question
        const index = questionIndex
        // A command is sent by its place in the list: only if that is still the one that was named
        const same = kind !== "command" || menuState.commands[index] === questionName
        closeQuestion()
        if (same)
            menuState.actionChosen(kind, kind === "command" ? index : -1)
    }

    function closeQuestion() {
        question = ""
        current = asker
    }

    function collapse() {
        if (["tile-microphone", "tile-mouse", "tile-fullscreen", "tile-stats", "leave"].indexOf(current) < 0)
            current = "tile-more"
        expanded = false
    }

    // The PC's commands are read again at each opening, and may change while the menu is open. A command
    // that went is no longer current or asked about: More is current then.
    function commandsChanged() {
        const count = menuState.commands.length
        const gone = function(name) {
            return name.indexOf("command-") === 0 && Number(name.substring(8)) >= count
        }
        if (question === "command" && questionIndex >= count) {
            question = ""
            current = "tile-more"
        } else if (gone(current)) {
            current = "tile-more"
        }
    }

    Connections {
        target: menuState
        function onChanged() { streamMenu.commandsChanged() }
    }

    function back() {
        if (question !== "")
            closeQuestion()
        else if (expanded)
            collapse()
        else
            closeRequested()
    }

    // When the stream is too low for the whole menu, the current item stays in sight
    function scrollFor(name) {
        const over = contentHeight - height
        const item = over > 0 ? itemNamed(name) : null
        if (!item)
            return 0
        // Read so that this is worked out again when they change
        const moved = item.y + (item.parent === flick.contentItem ? 0 : item.parent.y)
        const place = item.mapToItem(flick.contentItem, 0, 0, item.width, item.height)
        // As little as that needs, with some room around it: the header stays in sight while it can
        const room = 12
        return Math.max(0, Math.min(over, place.y - room, Math.round(place.y + place.height + room - height)))
    }

    // Nothing goes on to the game
    Keys.onPressed: function(event) {
        event.accepted = true
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_Right:
        case Qt.Key_Up:
        case Qt.Key_Down:
            armedKey = 0
            move(event.key)
            break
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
        case Qt.Key_Escape:
            if (!event.isAutoRepeat)
                armedKey = event.key
            break
        }
    }

    Keys.onReleased: function(event) {
        event.accepted = true
        if (event.isAutoRepeat || event.key !== armedKey || armedKey === 0)
            return
        armedKey = 0
        if (event.key === Qt.Key_Escape) {
            back()
        } else {
            const item = itemNamed(current)
            if (item)
                choose(item)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: 1
        border.color: Theme.border
    }

    Flickable {
        id: flick

        anchors.fill: parent
        contentWidth: width
        contentHeight: streamMenu.contentHeight
        contentY: streamMenu.scrollFor(streamMenu.current)
        interactive: false
        clip: streamMenu.contentHeight > streamMenu.height

        Item {
            id: header

            readonly property real buttonsWidth: leaveButton.width + (quitButton.visible ? streamMenu.gap + quitButton.width : 0)
            // The names beside the buttons when there is room for them, else above
            readonly property bool beside: width - buttonsWidth - 16 >= 200
            // The buttons one above the other when they don't fit side by side
            readonly property bool stacked: quitButton.visible && buttonsWidth > width
            readonly property real buttonsHeight: stacked ? 2 * leaveButton.height + streamMenu.gap : leaveButton.height

            x: streamMenu.pad
            y: streamMenu.pad
            width: streamMenu.innerWidth
            height: beside ? Math.max(names.height, buttonsHeight) : names.height + 12 + buttonsHeight

            Item {
                id: names
                y: header.beside ? Math.max(0, (header.height - height) / 2) : 0
                width: header.beside ? header.width - header.buttonsWidth - 16 : header.width
                height: pcName.y + pcName.height

                KitHeading {
                    id: gameName
                    width: parent.width
                    level: 2
                    text: menuState.gameName
                }

                Rectangle {
                    x: 1
                    y: pcName.y + Math.round((pcName.font.pixelSize * 1.2 - height) / 2)
                    width: 9
                    height: 9
                    radius: 4.5
                    color: Theme.accent
                    visible: pcName.text !== ""
                }

                KitText {
                    id: pcName
                    x: 16
                    y: gameName.height + 2
                    width: parent.width - x
                    muted: true
                    text: menuState.pcName
                }
            }

            MenuButton {
                id: leaveButton
                objectName: "leave"
                menu: streamMenu
                action: "leave"
                primary: true
                text: qsTr("Leave session")
                x: header.width - width
                y: header.beside ? (header.height - header.buttonsHeight) / 2 : names.height + 12
            }

            MenuButton {
                id: quitButton
                objectName: "quit"
                menu: streamMenu
                visible: streamMenu.expanded
                text: qsTr("Quit game and close")
                x: header.stacked ? header.width - width : leaveButton.x - streamMenu.gap - width
                y: header.stacked ? leaveButton.y + leaveButton.height + streamMenu.gap : leaveButton.y
            }
        }

        MenuTile {
            id: microphoneTile
            objectName: "tile-microphone"
            menu: streamMenu
            action: "microphone"
            x: streamMenu.tileX(0)
            y: streamMenu.tileY(0)
            width: Math.round(streamMenu.tileWidth)
            title: qsTr("Microphone")
            detail: streamMenu.microphoneWords(menuState.microphone)
            canAct: menuState.microphone === StreamMenuState.MicOn || menuState.microphone === StreamMenuState.MicMuted
        }

        MenuTile {
            id: mouseTile
            objectName: "tile-mouse"
            menu: streamMenu
            action: "mouse"
            x: streamMenu.tileX(1)
            y: streamMenu.tileY(1)
            width: Math.round(streamMenu.tileWidth)
            title: qsTr("Mouse")
            detail: menuState.mouseForDesktop ? qsTr("For the desktop") : qsTr("For games")
        }

        MenuTile {
            id: fullScreenTile
            objectName: "tile-fullscreen"
            menu: streamMenu
            action: "fullscreen"
            x: streamMenu.tileX(2)
            y: streamMenu.tileY(2)
            width: Math.round(streamMenu.tileWidth)
            title: qsTr("Full screen")
            detail: menuState.fullScreen ? qsTr("On", "full screen") : qsTr("Off", "full screen")
        }

        MenuTile {
            id: statsTile
            objectName: "tile-stats"
            menu: streamMenu
            action: "stats"
            x: streamMenu.tileX(3)
            y: streamMenu.tileY(3)
            width: Math.round(streamMenu.tileWidth)
            title: qsTr("Stats")
            detail: menuState.stats ? qsTr("On", "stats") : qsTr("Off", "stats")
        }

        MenuTile {
            id: moreTile
            objectName: "tile-more"
            menu: streamMenu
            x: streamMenu.tileX(4)
            y: streamMenu.tileY(4)
            width: Math.round(streamMenu.tileWidth)
            arrow: streamMenu.expanded ? -1 : 1
            title: streamMenu.expanded ? qsTr("Less") : qsTr("More")
            detail: streamMenu.expanded ? qsTr("Back to one row") : qsTr("Clipboard, PC…")
        }

        Rectangle {
            x: streamMenu.pad
            y: streamMenu.tilesBottom + 16
            width: streamMenu.innerWidth
            height: 1
            color: Theme.border
            visible: streamMenu.lowerHeight > 0
        }

        Item {
            id: more

            readonly property bool sideBySide: width >= 640
            readonly property bool withCommands: menuState.commands.length > 0
            readonly property int columnGap: 22
            // The shortcuts are a little wider
            readonly property real unit: (width - (withCommands ? 2 : 1) * columnGap) / (withCommands ? 3.15 : 2.15)

            x: streamMenu.pad
            y: streamMenu.lowerTop
            width: streamMenu.innerWidth
            height: sideBySide ? Math.max(clipboard.height, withCommands ? commands.height : 0, shortcuts.height)
                               : shortcuts.y + shortcuts.height
            visible: streamMenu.expanded && streamMenu.question === ""

            Item {
                id: clipboard
                width: more.sideBySide ? more.unit : more.width
                height: streamMenu.bottomOf(clipboard)

                KitHeading {
                    id: clipboardTitle
                    width: parent.width
                    text: qsTr("Clipboard")
                    font.pixelSize: 16
                    font.letterSpacing: -0.32
                }

                MenuTile {
                    id: copyRow
                    objectName: "copy"
                    menu: streamMenu
                    action: "copy"
                    filled: false
                    x: -sidePadding
                    y: streamMenu.below(copyRow, 2)
                    width: parent.width + 2 * sidePadding
                    title: qsTr("Copy from the PC")
                    detail: streamMenu.clipboardWords(menuState.copyFromPc)
                    canAct: menuState.copyFromPc === StreamMenuState.ClipAllowed
                }

                MenuTile {
                    id: sendRow
                    objectName: "send"
                    menu: streamMenu
                    action: "send"
                    filled: false
                    x: -sidePadding
                    y: streamMenu.below(sendRow, 2)
                    width: parent.width + 2 * sidePadding
                    title: qsTr("Send mine to the PC")
                    detail: streamMenu.clipboardWords(menuState.sendToPc)
                    canAct: menuState.sendToPc === StreamMenuState.ClipAllowed
                }
            }

            Item {
                id: commands
                visible: more.withCommands
                x: more.sideBySide ? more.unit + more.columnGap : 0
                y: more.sideBySide ? 0 : clipboard.height + 18
                width: more.sideBySide ? more.unit : more.width
                height: visible ? streamMenu.bottomOf(commands) : 0

                KitHeading {
                    width: parent.width
                    text: qsTr("PC commands")
                    font.pixelSize: 16
                    font.letterSpacing: -0.32
                }

                // The rows in an item of their own: when the list changes, Qt 5 makes them again at the end
                // of their parent's children, and the note under them must not come before them meanwhile
                Item {
                    id: commandRows
                    y: streamMenu.below(commandRows, 2)
                    width: parent.width
                    height: streamMenu.bottomOf(commandRows)

                    Repeater {
                        model: menuState.commands

                        MenuTile {
                            id: commandRow
                            readonly property int commandIndex: index
                            objectName: "command-" + index
                            menu: streamMenu
                            filled: false
                            x: -sidePadding
                            y: streamMenu.below(commandRow, 2)
                            width: commands.width + 2 * sidePadding
                            title: modelData
                        }
                    }
                }

                KitText {
                    id: commandsNote
                    y: streamMenu.below(commandsNote, 2)
                    width: parent.width
                    muted: true
                    text: qsTr("Set up in Apollo on this PC")
                }
            }

            Item {
                id: shortcuts
                x: more.sideBySide ? (more.withCommands ? 2 : 1) * (more.unit + more.columnGap) : 0
                y: more.sideBySide ? 0 : (more.withCommands ? commands.y + commands.height : clipboard.height) + 18
                width: more.sideBySide ? more.width - x : more.width
                height: streamMenu.bottomOf(shortcuts)

                Item {
                    id: shortcutsHead

                    // The keys held for all of them, beside the heading if there is room
                    readonly property bool inline: shortcutsTitle.implicitWidth + 8 + keysHeld.implicitWidth <= width

                    width: parent.width
                    height: inline ? shortcutsTitle.height : keysHeld.y + keysHeld.height

                    KitHeading {
                        id: shortcutsTitle
                        width: shortcutsHead.inline ? implicitWidth : parent.width
                        text: qsTr("Shortcuts during the game")
                        font.pixelSize: 16
                        font.letterSpacing: -0.32
                    }

                    KitText {
                        id: keysHeld
                        x: shortcutsHead.inline ? shortcutsTitle.implicitWidth + 8 : 0
                        y: shortcutsHead.inline ? shortcutsTitle.baselineOffset - baselineOffset : shortcutsTitle.height
                        width: parent.width - x
                        muted: true
                        text: menuState.isMac ? qsTr("Control+Option+Shift+") : qsTr("Ctrl+Alt+Shift+")
                    }
                }

                Repeater {
                    model: [
                        { words: qsTr("Mute microphone"), key: "K" },
                        { words: qsTr("Paste my text"), key: "V" },
                        { words: qsTr("Mouse and keyboard to the PC"), key: "Z" },
                        { words: qsTr("Leave session"), key: "Q" },
                        { words: qsTr("Quit game and close"), key: "E" }
                    ]

                    Item {
                        id: shortcutRow
                        y: streamMenu.below(shortcutRow, 0)
                        width: shortcuts.width
                        height: Math.max(30, shortcutWords.height + 10)

                        KitText {
                            id: shortcutWords
                            y: (parent.height - height) / 2
                            width: parent.width - 28
                            text: modelData.words
                            font.weight: Font.Bold
                        }

                        KitText {
                            anchors.right: parent.right
                            y: shortcutWords.y
                            muted: true
                            font.pixelSize: 15
                            text: modelData.key
                        }
                    }
                }
            }
        }

        MenuQuestion {
            id: questionBox
            menu: streamMenu
            x: streamMenu.pad
            y: streamMenu.lowerTop
            width: streamMenu.innerWidth
            visible: streamMenu.question !== ""
            danger: streamMenu.question === "quit"
            title: streamMenu.question === "quit" ? qsTr("Quit %1?").arg(menuState.gameName)
                                            : qsTr("Run %1 on %2?").arg(streamMenu.questionName).arg(menuState.pcName)
            body: streamMenu.question === "quit" ? qsTr("Unsaved progress is lost.") : qsTr("This PC decides what it does.")
            yesText: streamMenu.question === "quit" ? qsTr("Quit game") : qsTr("Run")
            noText: qsTr("Cancel")
        }
    }
}
