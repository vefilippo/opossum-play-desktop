import QtQuick 2.15

import ComputerModel 1.0
import "qrc:/gui/kit"

// "Your consoles": a card for each PC, and "Add a console". Give it a width; its height follows. It goes in
// a KitFocusArea, which moves the focus between the cards.
//
// It only says what the user asks for. PCs are named by uuid: rows move. action() names are
// showAll wake pin otp ports speed rename delete details. The focus is back on the card when it comes.
Item {
    id: list

    // A ComputerModel
    property var model: null
    property string selectedUuid

    // The user pressed this card, also when it is the selected one
    signal chosen(string uuid)
    signal action(string uuid, string name)
    signal addRequested()

    readonly property int gap: 16
    readonly property int columns: Math.max(1, Math.floor((width + gap) / (330 + gap)))
    readonly property int cardHeight: {
        let height = 0
        for (let i = 0; i < cards.count; i++) {
            const card = cards.itemAt(i)
            height = Math.max(height, card ? card.neededHeight : 0)
        }
        return height
    }
    // Whose menu is open, or was the last
    property string menuUuid

    // The control of the selected PC's card, or null
    function selectedCard() {
        const row = rowOf(selectedUuid)
        const card = row >= 0 ? cards.itemAt(row) : null
        return card ? card.main : null
    }

    // To the selected PC, else the first one, else the button
    function focusSelected() {
        const card = cards.itemAt(Math.max(0, rowOf(selectedUuid)))
        const control = card ? card.main : add
        control.takeFocus(Qt.TabFocusReason)
    }

    // Gives a control the focus that another one beside it had. It becomes active only if that was:
    // takeFocus() would take it from a dialog or another part of the screen.
    function inheritFocus(control, reason) {
        control.focusReason = reason
        control.focus = true
        // Moving it can set another one
        control.focusReason = reason
    }

    function rowOf(uuid) {
        for (let row = 0; row < shown.count; row++) {
            if (shown.get(row).uuid === uuid)
                return row
        }
        return -1
    }

    // The left edge of a column on a whole pixel; the last one ends at the right edge of the list
    function edge(column) {
        return Math.round(column * (width + gap) / columns)
    }

    // Brings "shown" up to date with the model
    function syncCards() {
        const pcs = []
        const rows = model ? model.rowCount() : 0
        for (let row = 0; row < rows; row++) {
            const read = role => model.data(model.index(row, 0), role)
            pcs.push({
                uuid: read(ComputerModel.UuidRole),
                name: read(ComputerModel.NameRole),
                online: read(ComputerModel.OnlineRole),
                paired: read(ComputerModel.PairedRole),
                cardState: read(ComputerModel.CardStateRole),
                runningGame: read(ComputerModel.RunningGameRole),
                wakeable: read(ComputerModel.WakeableRole),
                waking: read(ComputerModel.WakingRole)
            })
        }

        const stays = row => pcs.some(pc => pc.uuid === shown.get(row).uuid)
        let lost = null
        for (let row = shown.count - 1; row >= 0; row--) {
            if (stays(row))
                continue
            const reason = removeCard(row)
            if (reason === null)
                continue
            let above = row - 1
            while (above >= 0 && !stays(above))
                above--
            lost = { reason: reason, above: above >= 0 ? shown.get(above).uuid : "" }
        }
        pcs.forEach((pc, row) => {
            const before = rowOf(pc.uuid)
            if (before < 0) {
                shown.insert(row, pc)
                return
            }
            if (before !== row)
                shown.move(before, row, 1)
            if (pc.cardState !== ComputerModel.Off || !pc.wakeable || pc.waking)
                leaveWake(row)
            shown.set(row, pc)
        })
        // On to the card that took its place: the one after what was above it
        if (lost) {
            const next = cards.itemAt(Math.min(rowOf(lost.above) + 1, shown.count - 1))
            inheritFocus(next ? next.main : add, lost.reason)
        }
    }

    // Returns the reason of the focus if that was in this card, else null
    function removeCard(row) {
        if (menu.visible && menuUuid === shown.get(row).uuid)
            menu.close()
        const part = cards.itemAt(row).focusedPart()
        const reason = part ? part.focusReason : null
        shown.remove(row)
        return reason
    }

    // To be called before Wake hides or is disabled: nothing would have the focus then
    function leaveWake(row) {
        const card = cards.itemAt(row)
        if (card.wakeHasFocus)
            inheritFocus(card.main, card.focusedPart().focusReason)
    }

    function openMenu(row, item, atPoint, x, y) {
        const pc = shown.get(row)
        // The menu gives the focus back to what has it now, and Wake may be gone by then
        leaveWake(row)
        menuUuid = pc.uuid
        menu.entries = entriesFor(pc)
        if (atPoint)
            menu.openAtPoint(item, x, y)
        else
            menu.openAt(item)
    }

    function entriesFor(pc) {
        const ready = pc.online && pc.paired
        const unpaired = pc.online && !pc.paired
        return [
            { when: ready, text: qsTr("Show all games"), value: "showAll" },
            { when: !pc.online && pc.wakeable, text: qsTr("Wake"), value: "wake", enabled: !pc.waking },
            { when: unpaired, text: qsTr("Pair with a PIN"), value: "pin" },
            { when: unpaired, text: qsTr("Pair with a one-time password"), value: "otp" },
            { when: ready, text: qsTr("Test connection"), value: "speed" },
            { when: true, text: qsTr("Check blocked ports"), value: "ports" },
            { when: true, text: qsTr("Rename"), value: "rename" },
            { when: true, text: qsTr("Details"), value: "details" },
            { when: true, text: qsTr("Remove"), value: "delete", danger: true }
        ].filter(entry => entry.when)
    }

    implicitHeight: header.height + (shown.count ? 14 + Math.ceil(shown.count / columns) * (cardHeight + gap) - gap : 0)
    height: implicitHeight

    onModelChanged: syncCards()

    Connections {
        target: list.model
        function onDataChanged() { list.syncCards() }
        function onModelReset() { list.syncCards() }
        function onRowsInserted() { list.syncCards() }
        function onRowsRemoved() { list.syncCards() }
        function onRowsMoved() { list.syncCards() }
    }

    // A copy of the model that changes only where a PC did. The app's model is reset when a PC is found or
    // renamed: its cards would be made again, and what has the focus or is pressed would be lost.
    ListModel { id: shown }

    Item {
        id: header
        width: parent.width
        height: Math.max(title.height, add.height)

        KitHeading {
            id: title
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - add.width - list.gap
            level: 1
            text: qsTr("Your consoles")
            font.pixelSize: 28
            font.letterSpacing: -0.56
        }

        KitButton {
            id: add
            objectName: "addConsole"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: "+ " + accessibleName
            accessibleName: qsTr("Add a console")
            onClicked: list.addRequested()
        }
    }

    Repeater {
        id: cards
        model: shown

        ConsoleCard {
            readonly property int column: index % list.columns

            objectName: model.uuid
            x: list.edge(column)
            y: header.height + 14 + Math.floor(index / list.columns) * (list.cardHeight + list.gap)
            width: list.edge(column + 1) - list.gap - x
            height: list.cardHeight
            name: model.name
            cardState: model.cardState
            runningGame: model.runningGame
            wakeable: model.wakeable
            waking: model.waking
            selected: model.uuid === list.selectedUuid
            onChosen: list.chosen(model.uuid)
            onWakeRequested: list.action(model.uuid, "wake")
            onRemoveRequested: list.action(model.uuid, "delete")
            onMenuRequested: (item, atPoint, x, y) => list.openMenu(index, item, atPoint, x, y)
        }
    }

    KitMenu {
        id: menu
        onChosen: (value) => list.action(list.menuUuid, value)
    }
}
