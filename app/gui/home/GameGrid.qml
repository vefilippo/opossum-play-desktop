import QtQuick 2.15
import QtQuick.Window 2.15
import ComputerModel 1.0
import "qrc:/gui/kit"
import "qrc:/gui/kit/KitFocus.js" as Focus

// The games of the selected PC, or why there are none. It scrolls with the page: set its width, and the
// Flickable it is in. Whoever uses it calls appModel.showPc(), and does what the signals ask for.
Item {
    id: grid

    // SelectedPc.pc
    property var pc: null
    property var appModel: null
    // What showPc() was told
    property bool withHidden: false
    property Flickable flickable: null
    // A function that returns the control of the selected PC's card, or null. It gets the focus when
    // nothing here can have it: on another PC's card a second press would do something to that PC.
    property var fallback: null

    signal start(int appId, string name, bool resume)
    // The user has said yes. nextAppId is the game to play afterwards, or 0.
    signal quit(string name, int nextAppId, string nextName)
    signal pairRequested()
    signal wakeRequested()

    readonly property string uuid: pc ? pc.uuid : ""
    readonly property int card: pc ? pc.cardState : -1
    readonly property bool isOn: card === ComputerModel.Online || card === ComputerModel.Running
    readonly property bool hasGames: isOn && !!appModel && appModel.count > 0

    // A PC's list can come seconds after the PC is online, above all after pairing. One without games never
    // sends any: after this long, in milliseconds, that is said.
    property int patience: 15000
    readonly property bool isWaiting: isOn && !!appModel && !appModel.hasList
    property bool waitedLong: false

    readonly property int gap: 16
    readonly property int columns: Math.max(1, Math.floor((width + gap) / (180 + gap)))
    // The same for all, so that all covers are read at one size
    readonly property int coverWidth: Math.max(0, Math.floor((width + gap) / columns) - gap)
    readonly property int coverHeight: Math.round(coverWidth * 4 / 3)
    readonly property int nameHeight: Math.ceil(2 * metrics.lineSpacing) + 2
    readonly property int rowHeight: coverHeight + 8 + nameHeight

    // The rows that are at least half within one screen of the view
    readonly property real tilesTop: topIn(flickable, y, tiles.y, flickable ? flickable.contentHeight : 0, flickable ? flickable.contentY : 0)
    readonly property real view: flickable ? flickable.height : 0
    readonly property int firstRow: rowAt(-view + rowHeight / 2)
    readonly property int lastRow: hasGames && coverWidth > 0 ? rowAt(2 * view - rowHeight / 2) : -1

    // Covers are read again for another size only when the window has kept it for a moment
    property size pictureSize: Qt.size(0, 0)
    readonly property size wantedPictureSize: Qt.size(Math.round(coverWidth * Screen.devicePixelRatio),
                                                      Math.round(coverHeight * Screen.devicePixelRatio))

    // The control of the games that has the focus of the KitFocusArea around them, or had it when it went
    // or was hidden: { control, uuid, appId, index, reason }. That can be while the program is in the background,
    // while the focus is in another area or while another page covers this one: activeFocus tells nothing then.
    property var held: null
    readonly property bool heldIsThere: !!held && held.uuid === uuid && isThere(held.control)
    // Whether the page is, with or without a PC
    readonly property bool isShown: !!parent && parent.visible
    // The game that had it when the PC went off, while the focus stays in this part
    property int awayAppId: 0
    // The focus is on the wrong thing: a menu or a question closed because the games went and gave it to
    // whatever was near, or what has it belongs to another PC now
    property bool wasMisled: false

    // On whole pixels, and the last column ends where the grid does
    function columnStart(column) {
        return Math.floor(column * (width + gap) / columns)
    }

    // Where the tiles start, seen from the top of the view. The parameters are what it depends on.
    function topIn(flickable, y, tilesY, contentHeight, contentY) {
        return flickable ? tiles.mapToItem(flickable.contentItem, 0, 0).y - contentY : 0
    }

    function rowAt(viewY) {
        return Math.floor((viewY - tilesTop) / (rowHeight + gap))
    }

    function tileOf(appId) {
        for (let i = 0; i < repeater.count; i++) {
            const tile = repeater.itemAt(i)
            if (tile && tile.appId === appId)
                return tile
        }
        return null
    }

    function waitAnew() {
        waitedLong = false
        if (isWaiting)
            waiting.restart()
        else
            waiting.stop()
    }

    function isThere(control) {
        return !!control && control.visible && control.enabled
    }

    function noteFocus(control, appId) {
        if (!control.focus) {
            // Not when it was hidden or disabled, which can take the focus too
            if (held && held.control === control && isThere(control))
                held = null
        } else if (!held || held.control !== control || control.activeFocus) {
            held = { control: control, uuid: uuid, appId: appId, index: -1, reason: control.focusReason }
        }
    }

    // When the control that had the focus is gone: gives it to another. As "focus" and not with
    // takeFocus(), so that it stays where it is if that is in another area.
    function keepFocus() {
        const misled = wasMisled
        wasMisled = false
        if (!held || heldIsThere)
            return
        let area = grid.parent
        while (area && !(area instanceof KitFocusArea))
            area = area.parent
        const usable = area ? Focus.controls(area) : []
        // Another page covers this one: again when it is back
        if (!usable.length) {
            wasMisled = misled
            return
        }
        const lost = held
        if (!misled && usable.some(item => item.focus)) {
            held = null
            return
        }

        // The next steps look at where things are
        tiles.forceLayout()
        body.forceLayout()
        let target = null
        // Not to the games or buttons of a PC that was selected meanwhile
        const isSamePc = lost.uuid === uuid
        if (hasGames && isSamePc) {
            // The same game, the one in its place, or the first one
            const tile = tileOf(lost.appId || awayAppId) || repeater.itemAt(Math.max(0, Math.min(lost.index, repeater.count - 1)))
            target = tile ? tile.control : null
        }
        awayAppId = hasGames || !isSamePc ? 0 : lost.appId || awayAppId
        if (!target)
            target = (isSamePc && Focus.controls(grid)[0]) || (fallback ? fallback() : null)
        if (!usable.includes(target))
            target = Focus.closest(Focus.placeOf(grid, area.origin), usable, area.origin)
        held = null
        target.focusReason = lost.reason
        target.focus = true
        target.focusReason = lost.reason
    }

    function play(appId, name) {
        if (!hasGames)
            return
        const running = appModel.runningAppId
        if (running === 0 || running === appId)
            start(appId, name, running === appId)
        else
            question.ask(appId, name)
    }

    function openMenu(tile, control, x, y) {
        if (!hasGames)
            return
        menu.appId = tile.appId
        menu.entries = menu.entriesFor(tile)
        menu.openAtPoint(control, x, y)
    }

    // What was asked about games that aren't there any more
    function forget() {
        if (!menu.visible && !question.visible)
            return
        menu.close()
        question.reject()
        wasMisled = true
        Qt.callLater(keepFocus)
    }

    visible: !!pc
    implicitHeight: pc ? body.height : 0
    height: implicitHeight

    onHeldIsThereChanged: Qt.callLater(keepFocus)
    onIsShownChanged: Qt.callLater(keepFocus)

    onIsWaitingChanged: waitAnew()
    onUuidChanged: {
        waitAnew()
        awayAppId = 0
        if (held) {
            wasMisled = true
            Qt.callLater(keepFocus)
        }
        forget()
    }
    onHasGamesChanged: {
        if (!hasGames)
            forget()
        else if (!held)
            awayAppId = 0
    }

    onWantedPictureSizeChanged: settled.restart()

    Keys.onPressed: function(event) {
        if (!hasGames || (event.modifiers & ~Qt.KeypadModifier) !== 0
                || (event.key !== Qt.Key_Home && event.key !== Qt.Key_End))
            return
        event.accepted = true
        repeater.itemAt(event.key === Qt.Key_Home ? 0 : repeater.count - 1).takeFocus(Qt.TabFocusReason)
    }

    Timer {
        id: waiting
        interval: grid.patience
        onTriggered: grid.waitedLong = true
    }

    Timer {
        id: settled
        // The first time only until everything has its size
        interval: grid.pictureSize.width > 0 ? 300 : 0
        onTriggered: grid.pictureSize = grid.wantedPictureSize
    }

    FontMetrics {
        id: metrics
        font.family: Theme.bodyFont
        font.pixelSize: 15
        font.weight: Font.Bold
    }

    Column {
        id: body
        width: parent.width
        spacing: 14

        Item {
            width: parent.width
            // Always room for the button, so that nothing moves when a game starts or ends
            height: Math.max(40, words.height, quitButton.visible ? quitButton.height : 0)

            Column {
                id: words
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - (quitButton.visible ? quitButton.width + grid.gap : 0)
                spacing: 2

                KitHeading {
                    width: parent.width
                    text: grid.pc ? qsTr("On %1").arg(grid.pc.name) : ""
                    font.pixelSize: 21
                }

                KitText {
                    width: parent.width
                    visible: grid.withHidden && grid.isOn
                    muted: true
                    text: qsTr("Hidden games too")
                }
            }

            KitButton {
                id: quitButton
                objectName: "quitButton"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, Math.floor(parent.width / 2))
                visible: grid.isOn && !!grid.appModel && grid.appModel.runningAppId !== 0
                text: grid.appModel && grid.appModel.runningAppName !== "" ? qsTr("Quit %1").arg(grid.appModel.runningAppName)
                                                                           : qsTr("Quit game")
                enabled: visible
                onClicked: question.ask(0, "")
                onFocusChanged: grid.noteFocus(quitButton, 0)
                onFocusReasonChanged: grid.noteFocus(quitButton, 0)
            }
        }

        // The tiles are kept while the PC is off, without their covers
        Grid {
            id: tiles
            visible: grid.hasGames
            // Hidden ones would still take keys
            enabled: visible
            columns: grid.columns
            columnSpacing: grid.gap
            rowSpacing: grid.gap

            Repeater {
                id: repeater
                model: grid.appModel
                onItemRemoved: function(index, item) {
                    if (grid.held && grid.held.control === item.control) {
                        grid.held = { control: null, uuid: grid.held.uuid, appId: item.appId,
                                      index: index, reason: grid.held.reason }
                        Qt.callLater(grid.keepFocus)
                    }
                }

                GameTile {
                    id: tile

                    readonly property int column: index % grid.columns
                    readonly property int row: Math.floor(index / grid.columns)

                    objectName: "game" + appId
                    width: grid.columnStart(column + 1) - grid.columnStart(column) - grid.gap
                    height: grid.rowHeight
                    coverWidth: grid.coverWidth
                    coverHeight: grid.coverHeight
                    nameHeight: grid.nameHeight
                    pictureSize: grid.pictureSize
                    near: row >= grid.firstRow && row <= grid.lastRow
                    appId: model.appid
                    name: model.name
                    running: model.running
                    isHidden: model.hidden
                    isAutomatic: model.directLaunch
                    isAppCollectorGame: model.appCollectorGame
                    // Reading it makes the app ask the PC for it
                    picture: near && model.boxart || ""
                    onChosen: grid.play(appId, name)
                    onMenuRequested: (control, x, y) => grid.openMenu(tile, control, x, y)
                    onFocusNoted: (control) => grid.noteFocus(control, appId)
                }
            }
        }

        // Not in a Loader, which would be a focus scope of its own
        Column {
            width: parent.width
            visible: !!grid.pc && !grid.hasGames
            topPadding: 24
            bottomPadding: 24
            spacing: 16

            Loader {
                anchors.horizontalCenter: parent.horizontalCenter
                active: grid.card === ComputerModel.Off
                visible: active
                sourceComponent: Image {
                    objectName: "mascot"
                    width: 270
                    height: 115
                    source: "mascot-playing-dead-on-dark.svg"
                    sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                }
            }

            KitText {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width, 640)
                horizontalAlignment: Text.AlignHCenter
                color: Theme.textMuted
                text: {
                    switch (grid.card) {
                    case ComputerModel.Checking:
                        return qsTr("Checking…")
                    case ComputerModel.Off:
                        return qsTr("Turn on the PC to play.")
                    case ComputerModel.NotPaired:
                        return qsTr("Not paired yet.")
                    case ComputerModel.Unsupported:
                        return qsTr("This app doesn't support the PC's streaming software. Update Opossum Play, or install Apollo on the PC.")
                    default:
                        if (grid.waitedLong)
                            return qsTr("No games came from the PC. Add them in Apollo on the PC.")
                        if (grid.isWaiting)
                            return qsTr("Checking…")
                        return qsTr("No games to show. Hidden ones are in the card's menu, under Show all games.")
                    }
                }
            }

            KitButton {
                id: wakeButton
                objectName: "wakeButton"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, parent.width)
                visible: grid.card === ComputerModel.Off && grid.pc.wakeable
                enabled: visible
                // While the PC wakes it only looks disabled: it keeps the focus, which goes on to the games
                readonly property bool isWaking: !!grid.pc && grid.pc.waking
                opacity: isWaking ? 0.45 : 1
                primary: true
                text: isWaking ? qsTr("Waking…") : qsTr("Wake")
                onClicked: {
                    if (!isWaking)
                        grid.wakeRequested()
                }
                onFocusChanged: grid.noteFocus(wakeButton, 0)
                onFocusReasonChanged: grid.noteFocus(wakeButton, 0)
            }

            KitButton {
                id: pairButton
                objectName: "pairButton"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, parent.width)
                visible: grid.card === ComputerModel.NotPaired
                enabled: visible
                primary: true
                text: qsTr("Pair")
                onClicked: grid.pairRequested()
                onFocusChanged: grid.noteFocus(pairButton, 0)
                onFocusReasonChanged: grid.noteFocus(pairButton, 0)
            }
        }
    }

    // One for all tiles, for the game whose id it holds
    KitMenu {
        id: menu

        property int appId: 0

        function canHide(tile) {
            return tile.isHidden || (!tile.running && !tile.isAutomatic)
        }

        function entriesFor(tile) {
            const list = [{ text: tile.running ? qsTr("Resume") : qsTr("Play"), value: "play" }]
            if (tile.running)
                list.push({ text: qsTr("Quit game"), value: "quit", danger: true })
            list.push({ text: qsTr("Start automatically"), value: "automatic", checked: tile.isAutomatic, enabled: !tile.isHidden })
            list.push({ text: qsTr("Hide"), value: "hide", checked: tile.isHidden, enabled: canHide(tile) })
            return list
        }

        onChosen: function(value) {
            // It can have changed while the menu was open
            const tile = grid.tileOf(appId)
            if (!tile)
                return
            if (value === "play")
                grid.play(appId, tile.name)
            else if (value === "quit" && tile.running)
                question.ask(0, "")
            else if (value === "automatic" && !tile.isHidden)
                grid.appModel.setAppDirectLaunch(appId, !tile.isAutomatic)
            else if (value === "hide" && canHide(tile))
                grid.appModel.setAppHidden(appId, !tile.isHidden)
        }
    }

    QuitGameDialog {
        id: question
        appModel: grid.appModel
        onStart: (appId, name, resume) => {
            if (grid.tileOf(appId))
                grid.start(appId, name, resume)
        }
        onQuit: (name, nextAppId, nextName) => {
            // Not for a game that is gone
            if (nextAppId === 0 || grid.tileOf(nextAppId))
                grid.quit(name, nextAppId, nextName)
        }
    }
}
