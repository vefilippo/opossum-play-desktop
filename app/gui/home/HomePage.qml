import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Window 2.15

import AppModel 1.0
import ComputerManager 1.0
import ComputerModel 1.0
import SelectedPc 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui"
import "qrc:/gui/home"
import "qrc:/gui/kit"
import "qrc:/gui/kit/KitFocus.js" as Focus

// The home screen: a header that stays, and one page that scrolls, with the PCs on top and the games of the
// selected one below. It joins ConsoleList, GameGrid and ConsoleDialogs, and does what they ask for.
//
// PCs are named by uuid and games by app id. A menu can be open for a while, so what it asks for is
// compared with how the PC is now.
//
// Goes in main.qml's StackView, whose id the pages of a stream need.
FocusScope {
    id: page

    // The version that can be downloaded, or ""
    property string updateVersion: ""

    signal settingsRequested()
    signal helpRequested()
    signal updateRequested()

    // SelectedPc.pc, for Settings
    readonly property var selectedPc: selected.pc

    readonly property int margin: 28
    property bool ready: false
    property bool isEmpty: true
    // The PC whose hidden games are shown too, or ""
    property string hiddenUuid: ""

    // A game that was started or quit from here, until the page is back. Then the page shows it, and goes
    // after it when it moves in the list: a game that runs is the first one, but the PC tells so later.
    property int playedId: 0
    property string playedUuid: ""
    property bool isPlaying: false

    // The selected card gets the focus as soon as the page has it: at the start, and when there are PCs again
    property bool cardIsNext: false
    // What the page gave the focus to by itself: the user has done nothing yet while it is still there
    property Item placed: null

    // Where the page was when the games of the PC went, to be there again when they are back:
    // { uuid, y, count, shortY }. shortY is where the shorter page put it.
    property var before: null

    // consoleList.height, set after the page has moved with it
    property real consolesHeight: 0

    function addConsole() {
        dialogs.add()
    }

    // --- The PCs ---

    function read(uuid, role) {
        return consoles.data(consoles.index(consoles.indexOf(uuid), 0), role)
    }

    function isIn(uuid) {
        return consoles.indexOf(uuid) >= 0
    }

    // For the user, who may want its hidden games too
    function choose(uuid, hiddenToo) {
        hiddenUuid = hiddenToo ? uuid : ""
        selected.choose(uuid)
        StreamingPreferences.saveLastPc()
        showGames()
    }

    function showGames() {
        if (ready)
            games.showPc(selected.uuid, hiddenUuid !== "" && hiddenUuid === selected.uuid)
    }

    function pressCard(uuid) {
        if (!isIn(uuid))
            return
        choose(uuid, false)
        switch (read(uuid, ComputerModel.CardStateRole)) {
        case ComputerModel.NotPaired:
            pair(uuid)
            break
        case ComputerModel.Unsupported:
            dialogs.explainUnsupported(uuid)
            break
        case ComputerModel.Online:
            startAutomatically()
        }
    }

    function act(uuid, name) {
        if (!isIn(uuid))
            return
        const online = read(uuid, ComputerModel.OnlineRole)
        const paired = read(uuid, ComputerModel.PairedRole)
        if (name === "showAll" && online && paired)
            choose(uuid, true)
        else if (name === "wake")
            wake(uuid)
        else if (name === "pin" && online && !paired)
            dialogs.pairWithPin(uuid)
        else if (name === "otp" && online && !paired)
            dialogs.pairWithOtp(uuid)
        else if (name === "speed" && online && paired)
            dialogs.speedTest(uuid)
        else if (name === "ports")
            dialogs.checkPorts()
        else if (name === "rename")
            dialogs.rename(uuid)
        else if (name === "delete")
            dialogs.remove(uuid)
        else if (name === "details")
            dialogs.details(uuid)
    }

    function pair(uuid) {
        if (isIn(uuid) && read(uuid, ComputerModel.CardStateRole) === ComputerModel.NotPaired)
            dialogs.pair(uuid)
    }

    // The model does nothing for one that is on
    function wake(uuid) {
        const row = consoles.indexOf(uuid)
        if (row >= 0)
            consoles.wakeComputer(row)
    }

    function followList() {
        const wasEmpty = isEmpty
        isEmpty = consoles.rowCount() === 0
        if (wasEmpty && !isEmpty && ready)
            cardIsNext = content.focus
        Qt.callLater(focusCard)
        // A renamed PC can have another place
        Qt.callLater(content.keepInView)

        // The answer to quitting a game never comes when its PC is gone
        if (isPlaying && !isIn(playedUuid) && stackView.currentItem instanceof QuitSegue)
            stackView.pop(page)
    }

    function focusCard() {
        if (!cardIsNext || isEmpty || !content.activeFocus)
            return
        cardIsNext = false
        placeOnCard()
    }

    function placeOnCard() {
        consoleList.focusSelected()
        placed = Window.activeFocusItem
    }

    // --- The games ---

    function startAutomatically() {
        const appId = games.runningAppId === 0 ? games.directLaunchAppId() : 0
        const tile = appId !== 0 ? gameGrid.tileOf(appId) : null
        if (tile)
            start(appId, tile.name, false)
    }

    // Not twice: a second press can come while the next page slides in
    function isOnTop() {
        return stackView.currentItem === page
    }

    function start(appId, name, resume) {
        const session = isOnTop() ? games.createSessionForApp(appId) : null
        if (!session)
            return
        leaveFor(appId)
        open("StreamSegue", { appName: name, session: session, isResume: resume })
    }

    function quit(name, nextAppId, nextName) {
        if (!isOnTop())
            return
        const next = nextAppId !== 0 ? games.createSessionForApp(nextAppId) : null
        leaveFor(nextAppId || games.runningAppId)
        open("QuitSegue", {
            appName: name,
            quitRunningAppFn: () => games.quitRunningApp(),
            nextAppName: next ? nextName : "",
            nextSession: next
        })
    }

    function open(file, properties) {
        stackView.push(Qt.createComponent("qrc:/gui/" + file + ".qml").createObject(stackView, properties))
    }

    function leaveFor(appId) {
        playedId = appId
        playedUuid = selected.uuid
        isPlaying = true
    }

    function showPlayed() {
        const tile = playedUuid === selected.uuid && gameGrid.hasGames ? gameGrid.tileOf(playedId) : null
        if (!tile)
            return
        // It may have moved a moment ago
        for (let p = tile.parent; p !== gameGrid; p = p.parent) {
            if (p.forceLayout)
                p.forceLayout()
        }
        const control = tile.control
        if (page.activeFocus) {
            content.focusItem(control)
            return
        }
        // It can't scroll to it now, but does so when the focus is there and that is news to it
        content.lastFocused = null
        // Another program is active, or a message about the stream is open and has the focus, which comes
        // here when it closes. main.qml has noted the page for the dialogs, and this is now its control.
        control.focusReason = Qt.TabFocusReason
        control.focus = true
        control.focusReason = Qt.TabFocusReason
        content.focus = true
    }

    // --- Keys: Down from a card leads to the games and Up from the games to a card, never to a button on it ---

    function cardsOf(items) {
        return items.filter(item => item.parent instanceof ConsoleCard && item === item.parent.main)
    }

    function goDownFromCards() {
        const items = Focus.controls(consoleList)
        const current = items.find(item => item.activeFocus)
        if (!current)
            return false
        const from = Focus.placeOf(current, content.origin)
        const below = Focus.next(from, current.parent instanceof ConsoleCard ? items : cardsOf(items), content.origin, Qt.Key_Down)
        if (below)
            return content.focusItem(below)
        // The button that quits a game lies above them
        const inGames = Focus.controls(gameGrid)
        const tiles = inGames.filter(item => item.parent instanceof GameTile)
        return content.focusItem(Focus.next(from, tiles.length ? tiles : inGames, content.origin, Qt.Key_Down))
    }

    function goUpFromGames() {
        const items = Focus.controls(gameGrid)
        const current = items.find(item => item.activeFocus)
        if (!current)
            return false
        const from = Focus.placeOf(current, content.origin)
        if (Focus.next(from, items, content.origin, Qt.Key_Up))
            return false
        return content.focusItem(Focus.next(from, cardsOf(Focus.controls(consoleList)), content.origin, Qt.Key_Up))
    }

    // --- Nothing moves under the user ---

    // Whether the user is at the games, not at the cards
    function isAtGames() {
        if (!gameGrid.visible)
            return false
        // About to be pressed. Not a HoverHandler: on Qt 5 the tiles keep the mouse to themselves.
        if (Focus.controls(gameGrid).some(item => item.hovered))
            return true
        const item = content.lastFocused
        if (item && content.inView)
            return Focus.contains(gameGrid, item)
        return gameGrid.y - scroller.contentY < scroller.height / 2
    }

    // Another row of cards, or higher ones: the games stay where they are on the screen
    function followConsolesHeight() {
        const change = consoleList.height - consolesHeight
        if (ready && change !== 0 && !isEmpty && isAtGames())
            scroller.contentY = Math.max(0, scroller.contentY + change)
        consolesHeight = consoleList.height
    }

    function noteShortPage() {
        if (before && !gameGrid.hasGames && before.shortY < 0)
            before.shortY = scroller.contentY
    }

    function goBackToBefore() {
        if (!before || !gameGrid.hasGames)
            return
        const untouched = scroller.contentY === (before.shortY < 0 ? before.y : before.shortY)
        if (!untouched || before.uuid !== selected.uuid || games.count < before.count) {
            before = null
        } else if (scroller.contentHeight - scroller.height >= before.y) {
            scroller.contentY = before.y
            before = null
        }
    }

    objectName: "homePage"

    Component.onCompleted: {
        consoles.initialize(ComputerManager)
        games.initialize(ComputerManager)
        consolesHeight = consoleList.height
        ready = true
        showGames()
        placeOnCard()
        // It isn't in a window yet
        placed = null
        cardIsNext = true
    }

    T.StackView.onActivated: {
        if (!isPlaying)
            return
        isPlaying = false
        // When the page has the focus
        Qt.callLater(showPlayed)
    }

    ComputerModel {
        id: consoles
    }

    AppModel {
        id: games
    }

    SelectedPc {
        id: selected

        property string previousUuid: ""

        model: consoles
        lastUuid: StreamingPreferences.lastPc
        onLastUuidChanged: StreamingPreferences.lastPc = lastUuid
        onUuidChanged: {
            // The first card until now
            if (previousUuid === "" && page.placed && page.placed === content.lastFocused) {
                page.cardIsNext = true
                Qt.callLater(page.focusCard)
            }
            previousUuid = uuid
            page.showGames()
        }
    }

    Connections {
        target: consoles
        function onModelReset() { page.followList() }
        function onRowsInserted() { page.followList() }
        function onRowsRemoved() { page.followList() }
    }

    Connections {
        target: games
        function onRunningAppChanged() {
            // Only while the user is still there
            const tile = page.playedId !== 0 && !page.isPlaying ? gameGrid.tileOf(page.playedId) : null
            if (tile && tile.control.focus && content.inView)
                Qt.callLater(page.showPlayed)
        }
    }

    Connections {
        target: gameGrid
        function onHasGamesChanged() {
            if (!gameGrid.hasGames)
                page.before = { uuid: selected.uuid, y: scroller.contentY, count: games.count, shortY: -1 }
            else
                Qt.callLater(page.goBackToBefore)
        }
    }

    ConsoleDialogs {
        id: dialogs
        computerModel: consoles
        onPaired: (uuid) => page.choose(uuid, false)
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    // Around the areas and not on them: only an arrow that leads nowhere in them comes here
    Item {
        width: parent.width
        height: 66
        Keys.onDownPressed: content.focusFirst()

        KitFocusArea {
            id: header
            objectName: "header"
            anchors.fill: parent

            Image {
                id: logo
                x: page.margin
                anchors.verticalCenter: parent.verticalCenter
                width: Math.round(height * 2010.8 / 310)
                height: 36
                source: "lockup-opossum-play-small-on-dark.svg"
                sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                Accessible.role: Accessible.Graphic
                Accessible.name: "Opossum Play"
            }

            Row {
                id: buttons
                anchors.right: parent.right
                anchors.rightMargin: page.margin
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                KitButton {
                    objectName: "update"
                    width: Math.min(implicitWidth, header.width - logo.x - logo.width - page.margin - 2 * buttons.spacing
                                                   - helpButton.width - settingsButton.width - 24)
                    visible: page.updateVersion !== "" && SystemProperties.hasBrowser
                    text: qsTr("Version %1 is available").arg(page.updateVersion)
                    onClicked: page.updateRequested()
                }

                KitButton {
                    id: helpButton
                    objectName: "help"
                    visible: SystemProperties.hasBrowser
                    text: qsTr("Help")
                    onClicked: page.helpRequested()
                }

                KitButton {
                    id: settingsButton
                    objectName: "settings"
                    text: qsTr("Settings")
                    onClicked: page.settingsRequested()
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.border
        }
    }

    Item {
        anchors.fill: parent
        anchors.topMargin: 66
        Keys.onUpPressed: header.focusItem(settingsButton)

        KitFocusArea {
            id: content
            objectName: "content"
            anchors.fill: parent
            flickable: scroller
            focus: true
            onActiveFocusChanged: Qt.callLater(page.focusCard)

            Flickable {
                id: scroller
                objectName: "scroller"
                anchors.fill: parent
                contentHeight: {
                    if (page.isEmpty)
                        return empty.y + empty.height + 26
                    return hint.visible ? hint.y + hint.height + 26 : gameGrid.y + gameGrid.height + 26
                }
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                T.ScrollBar.vertical: KitScrollBar {}
                onContentHeightChanged: {
                    Qt.callLater(page.noteShortPage)
                    Qt.callLater(page.goBackToBefore)
                }

                ConsoleList {
                    id: consoleList
                    objectName: "consoles"
                    x: page.margin
                    y: 22
                    width: scroller.width - 2 * page.margin
                    model: consoles
                    selectedUuid: selected.uuid
                    onHeightChanged: page.followConsolesHeight()
                    onChosen: (uuid) => page.pressCard(uuid)
                    onAction: (uuid, name) => page.act(uuid, name)
                    onAddRequested: page.addConsole()
                    Keys.onDownPressed: (event) => event.accepted = page.goDownFromCards()
                }

                GameGrid {
                    id: gameGrid
                    objectName: "games"
                    x: page.margin
                    y: consoleList.y + page.consolesHeight + 24
                    width: consoleList.width
                    pc: selected.pc
                    appModel: games
                    withHidden: page.hiddenUuid !== "" && page.hiddenUuid === selected.uuid
                    flickable: scroller
                    fallback: () => consoleList.selectedCard()
                    onStart: (appId, name, resume) => page.start(appId, name, resume)
                    onQuit: (name, nextAppId, nextName) => page.quit(name, nextAppId, nextName)
                    onPairRequested: page.pair(selected.uuid)
                    onWakeRequested: page.wake(selected.uuid)
                    Keys.onUpPressed: (event) => event.accepted = page.goUpFromGames()
                }

                // Nothing was ever chosen and no PC is on
                KitText {
                    id: hint
                    objectName: "hint"
                    anchors.horizontalCenter: gameGrid.horizontalCenter
                    y: gameGrid.y + 24
                    width: Math.min(gameGrid.width, 640)
                    horizontalAlignment: Text.AlignHCenter
                    visible: !page.isEmpty && !page.selectedPc
                    muted: true
                    text: qsTr("Choose a console to see its games.")
                }

                Column {
                    id: empty
                    objectName: "empty"
                    x: page.margin
                    y: gameGrid.y + 24
                    width: consoleList.width
                    visible: page.isEmpty
                    spacing: 16

                    Image {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 248
                        height: 153
                        source: "mascot-waiting-on-dark.svg"
                        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                    }

                    KitText {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("No consoles yet. Add your PC to start playing.")
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: StreamingPreferences.enableMdns
                        spacing: 12

                        KitBusy {
                            anchors.verticalCenter: parent.verticalCenter
                            running: page.isEmpty && StreamingPreferences.enableMdns
                        }

                        KitText {
                            muted: true
                            text: qsTr("Looking on your network…")
                        }
                    }
                }
            }
        }
    }
}
