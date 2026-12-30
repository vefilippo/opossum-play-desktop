import QtQuick 2.15

import ComputerManager 1.0
import ComputerModel 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

// Everything the home screen asks or says about a console. The list can change while a dialog is open:
// a dialog keeps the uuid of its PC, looks up the row when it acts, and closes when the PC is gone.
Item {
    id: dialogs

    property var computerModel: null

    // The PC is paired and its card says so. Not after the user cancelled.
    signal paired(string uuid)

    // The PC the open dialog is about, or "", its row (-1 when it is gone) and the last name it had
    property string uuid: ""
    property int row: -1
    property string pcName: ""

    // The pairing that is waited for, 0 for none. The model counts them, so that the error of one that
    // was cancelled isn't taken for the error of the next.
    property int attempt: 0
    property bool withOtp: false

    property string wantedAddress: ""

    // Another one in the tests
    property url speedTestDialog: "qrc:/gui/SpeedTestDialog.qml"
    property var openSpeedTest: null

    readonly property string helpUrl: "https://github.com/vefilippo/opossum-play-desktop/blob/publish/docs/help.md#setting-up-a-host"

    function add() {
        askForAddress("")
    }

    function askForAddress(suggestion) {
        forget()
        address.text = suggestion
        addDialog.open()
    }

    // With a one-time password if the PC runs Apollo, else with a PIN
    function pair(uuid) {
        if (!take(uuid))
            return
        if (read(ComputerModel.ApolloVersionRole))
            pairWithOtp(uuid)
        else
            pairWithPin(uuid)
    }

    function pairWithPin(uuid) {
        if (!take(uuid))
            return
        withOtp = false
        pinDialog.pin = computerModel.generatePinString()
        attempt = computerModel.pairComputer(computerModel.indexOf(uuid), pinDialog.pin)
        pinDialog.open()
    }

    function pairWithOtp(uuid) {
        if (take(uuid))
            otpDialog.open()
    }

    function rename(uuid) {
        if (take(uuid))
            renameDialog.open()
    }

    function remove(uuid) {
        if (take(uuid))
            removeDialog.open()
    }

    // The first line of each part is its heading, and the names before a colon are quieter than what follows
    function formattedDetails(details) {
        const escaped = details.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        return escaped.split("\n\n").map(part => {
            const lines = part.split("\n")
            const heading = `<span style="font-family:'${Theme.headingFont}'; font-size:17px; font-weight:600">${lines[0]}</span>`
            return [heading].concat(lines.slice(1).map(line =>
                line.replace(/^([^:]+:) /, `<span style="color:${Theme.textMuted}">$1</span> `))).join("<br>")
        }).join("<br><br>")
    }

    function details(uuid) {
        if (!take(uuid))
            return
        detailsText.text = formattedDetails(read(ComputerModel.DetailsRole))
        detailsDialog.open()
    }

    // Of the network this device is in
    function checkPorts() {
        forget()
        portsDialog.open()
        portsQuestion.ask()
    }

    function explainUnsupported(uuid) {
        if (take(uuid))
            fail(qsTr("%1 isn't supported").arg(pcName),
                 qsTr("This version of Opossum Play doesn't support the PC's streaming software. Update Opossum Play, or install Apollo on the PC."), "")
    }

    function speedTest(uuid) {
        if (!take(uuid))
            return
        const component = Qt.createComponent(speedTestDialog)
        const dialog = component.createObject(dialogs, {
            computerModel: computerModel,
            computerIndex: Qt.binding(() => dialogs.row),
            pcName: Qt.binding(() => dialogs.pcName)
        })
        if (!dialog) {
            console.warn(component.errorString())
            return
        }
        dialog.closed.connect(() => {
            // The app may be closing
            if (!dialogs)
                return
            openSpeedTest = null
            dialog.destroy()
        })
        openSpeedTest = dialog
        dialog.open()
    }

    function take(newUuid) {
        uuid = newUuid
        attempt = 0
        follow()
        return row >= 0
    }

    function forget() {
        uuid = ""
        attempt = 0
        row = -1
    }

    function read(role) {
        return computerModel.data(computerModel.index(computerModel.indexOf(uuid), 0), role)
    }

    // After every change of the list
    function follow() {
        if (uuid === "")
            return
        row = computerModel.indexOf(uuid)
        if (row >= 0)
            pcName = read(ComputerModel.NameRole)
        else
            closeAll()
    }

    // The dialogs about a PC, without doing what they ask
    function closeAll() {
        attempt = 0
        for (const dialog of [pinDialog, otpDialog, otpBusyDialog, renameDialog, removeDialog, detailsDialog, errorDialog, openSpeedTest]) {
            if (dialog)
                dialog.close()
        }
    }

    // retry: what "Try again" leads to, "pairing", "address" or nothing
    function fail(title, message, retry) {
        errorDialog.title = title
        errorDialog.message = message
        errorDialog.retry = retry
        errorDialog.open()
    }

    // An IPv6 address needs brackets, or its colons are taken for the one before a port
    function withBrackets(address) {
        return /^[0-9a-f.]*:[0-9a-f.]*:[0-9a-f.:]*(%.*)?$/i.test(address) ? "[" + address.replace("%", "%25") + "]" : address
    }

    objectName: "consoleDialogs"
    visible: false

    Connections {
        target: dialogs.computerModel

        function onModelReset() { dialogs.follow() }
        function onRowsInserted() { dialogs.follow() }
        function onRowsRemoved() { dialogs.follow() }
        function onRowsMoved() { dialogs.follow() }
        function onDataChanged() { dialogs.follow() }

        function onPairingCompleted(uuid, error, attempt) {
            const isPairing = pinDialog.visible || otpDialog.visible || otpBusyDialog.visible
                              || (errorDialog.visible && errorDialog.retry === "pairing")
            if (uuid !== dialogs.uuid || !isPairing)
                return
            // Paired is paired, also by an attempt that was cancelled
            if (error === undefined) {
                dialogs.closeAll()
                dialogs.paired(uuid)
            } else if (attempt === dialogs.attempt) {
                dialogs.closeAll()
                dialogs.fail(qsTr("%1 wasn't paired").arg(dialogs.pcName), error, "pairing")
            }
        }

        function onConnectionTestCompleted(result, blockedPorts) {
            if (!portsQuestion.isAnswer(portsDialog.visible))
                return
            portsDialog.close()
            if (result === -1) {
                portsResultDialog.title = qsTr("The network couldn't be tested")
                portsResultDialog.message = qsTr("None of Opossum Play's test servers can be reached from this computer. Check your Internet connection or try again later.")
            } else if (result === 0) {
                portsResultDialog.title = qsTr("No blocked ports found")
                portsResultDialog.message = qsTr("This network does not appear to be blocking Opossum Play. If you still have trouble connecting, check your PC's firewall settings.")
                        + "\n\n" + qsTr("If you are trying to stream over the Internet, install the Moonlight Internet Hosting Tool on your gaming PC and run the included Internet Streaming Tester to check your gaming PC's Internet connection.")
            } else {
                portsResultDialog.title = qsTr("Some ports are blocked")
                portsResultDialog.message = qsTr("This network seems to be blocking Opossum Play. Streaming over the Internet may not work while you use it.")
                        + "\n\n" + qsTr("The following network ports were blocked:") + "\n" + blockedPorts
            }
            portsResultDialog.open()
        }
    }

    Connections {
        target: ComputerManager

        function onComputerAddCompleted(success, detectedPortBlocking) {
            if (!addQuestion.isAnswer(addBusyDialog.visible))
                return
            addBusyDialog.close()
            if (success)
                return
            let message = qsTr("Can't reach a console at \"%1\". Check that the PC is on and the address is right, then try again.").arg(dialogs.wantedAddress)
            if (detectedPortBlocking)
                message += "\n\n" + qsTr("This network seems to be blocking Opossum Play. Streaming over the Internet may not work while you use it.")
            dialogs.fail(qsTr("The console wasn't added"), message, "address")
        }
    }

    // Something whose answer doesn't say what it is the answer to, so only one is asked at a time. After
    // Cancel the answer is still to come, and the next question waits for that.
    component Question: QtObject {
        property bool asked: false
        property bool cancelled: false

        signal send()

        function ask() {
            if (asked)
                return
            asked = true
            send()
        }

        function cancel() {
            cancelled = asked
        }

        // For each answer that comes: whether it is to what is asked now. "waiting": someone waits for one.
        function isAnswer(waiting) {
            if (asked && !cancelled) {
                asked = false
                return true
            }
            asked = false
            cancelled = false
            if (waiting)
                ask()
            return false
        }
    }

    Question {
        id: addQuestion
        onSend: ComputerManager.addNewHostManually(dialogs.withBrackets(dialogs.wantedAddress))
    }

    Question {
        id: portsQuestion
        // The model wants a row but doesn't use it
        onSend: dialogs.computerModel.testConnectionForComputer(0)
    }

    // Something is going on that can only be cancelled. It opens right after a press of Return, and a
    // second press must not cancel it: the focus starts on something that has no use for Return.
    component BusyDialog: KitDialog {
        id: busyDialog

        // What a screen reader says when it opens
        property string spoken: message

        busy: true
        acceptText: ""
        rejectText: qsTr("Cancel")
        onOpened: restingPlace.forceActiveFocus(Qt.TabFocusReason)

        Item {
            id: restingPlace
            objectName: "restingPlace"
            // Over the title, where it takes no room
            parent: busyDialog.contentItem
            x: busyDialog.margin
            y: busyDialog.margin
            width: parent.width - 2 * x
            height: 24
            activeFocusOnTab: true
            Accessible.role: Accessible.StaticText
            Accessible.name: busyDialog.spoken
            Accessible.focusable: true
        }
    }

    BusyDialog {
        id: pinDialog

        property string pin: ""
        // Read one by one
        readonly property string spokenPin: pin.split("").join(" ")

        objectName: "pinDialog"
        spoken: message + " " + spokenPin
        title: qsTr("Pair %1").arg(dialogs.pcName)
        message: qsTr("Enter this PIN on the PC. With Apollo or Sunshine, do it on their web page, under PIN. This closes by itself when the PC is paired.")
        onRejected: dialogs.attempt = 0

        // Figures of one width: Qt 5 can't ask the font for them
        Row {
            objectName: "pin"
            anchors.horizontalCenter: parent.horizontalCenter
            Accessible.role: Accessible.StaticText
            Accessible.name: pinDialog.spokenPin

            Repeater {
                model: pinDialog.pin.split("")

                KitText {
                    width: 44
                    text: modelData
                    font.pixelSize: 52
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.ignored: true
                }
            }
        }
    }

    KitDialog {
        id: otpDialog

        function clear() {
            // Unlike clear(), this also empties the undo history
            otpPin.text = ""
            otpPassphrase.text = ""
        }

        objectName: "otpDialog"
        title: qsTr("Pair %1").arg(dialogs.pcName)
        message: qsTr("Open Apollo's web page on the PC and ask for a one-time password there. Then enter the PIN that Apollo shows.")
        acceptText: qsTr("Pair")
        rejectText: qsTr("Cancel")
        acceptEnabled: /^[0-9]{4}$/.test(otpPin.text)
        // It closes before it says "accepted", which still needs the text
        onClosed: Qt.callLater(clear)
        onAccepted: {
            dialogs.withOtp = true
            dialogs.attempt = dialogs.computerModel.pairComputerWithOTP(dialogs.computerModel.indexOf(dialogs.uuid),
                                                                        otpPin.text, otpPassphrase.text)
            otpBusyDialog.open()
        }

        KitRow {
            title: qsTr("PIN")
            help: qsTr("4 digits")

            KitField {
                id: otpPin
                objectName: "otpPin"
                implicitWidth: 110
                inputMethodHints: Qt.ImhDigitsOnly
                validator: RegularExpressionValidator { regularExpression: /[0-9]{0,4}/ }
                onAccepted: {
                    if (otpDialog.acceptEnabled)
                        otpPassphrase.forceActiveFocus(Qt.TabFocusReason)
                }
            }
        }

        KitRow {
            title: qsTr("Passphrase")
            help: qsTr("Only if you set one in Apollo")

            KitField {
                id: otpPassphrase
                objectName: "otpPassphrase"
                implicitWidth: 200
                onAccepted: otpDialog.accept()
            }
        }
    }

    BusyDialog {
        id: otpBusyDialog
        objectName: "otpBusyDialog"
        title: qsTr("Pair %1").arg(dialogs.pcName)
        message: qsTr("Pairing with Apollo. This may take a few seconds.")
        onRejected: dialogs.attempt = 0
    }

    KitDialog {
        id: addDialog
        objectName: "addDialog"
        title: qsTr("Add a console")
        message: qsTr("The PC's address or name on the network, for example 192.168.1.20.")
        acceptText: qsTr("Add")
        rejectText: qsTr("Cancel")
        acceptEnabled: address.text.trim() !== ""
        onAccepted: {
            dialogs.wantedAddress = address.text.trim()
            addBusyDialog.open()
            addQuestion.ask()
        }

        KitField {
            id: address
            objectName: "address"
            width: parent.width
            placeholder: qsTr("Address")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onAccepted: addDialog.accept()
        }
    }

    BusyDialog {
        id: addBusyDialog
        objectName: "addBusyDialog"
        title: qsTr("Add a console")
        message: qsTr("Looking for a console at \"%1\"…").arg(dialogs.wantedAddress)
        onAboutToHide: addQuestion.cancel()
    }

    KitDialog {
        id: renameDialog

        property string before: ""

        objectName: "renameDialog"
        title: qsTr("Rename %1").arg(dialogs.pcName)
        acceptText: qsTr("Rename")
        rejectText: qsTr("Cancel")
        onAboutToShow: {
            before = dialogs.pcName
            newName.text = before
        }
        onOpened: newName.selectAll()
        onAccepted: {
            const name = newName.text.trim()
            if (name !== "" && name !== before)
                dialogs.computerModel.renameComputer(dialogs.computerModel.indexOf(dialogs.uuid), name)
        }

        KitField {
            id: newName
            objectName: "newName"
            width: parent.width
            placeholder: qsTr("Name")
            onAccepted: renameDialog.accept()
        }
    }

    KitDialog {
        id: removeDialog
        objectName: "removeDialog"
        title: qsTr("Remove %1?").arg(dialogs.pcName)
        message: qsTr("To play on it again, you will have to pair it again.")
        acceptText: qsTr("Remove")
        rejectText: qsTr("Cancel")
        danger: true
        onAccepted: dialogs.computerModel.deleteComputer(dialogs.computerModel.indexOf(dialogs.uuid))
    }

    KitDialog {
        id: detailsDialog
        objectName: "detailsDialog"
        title: qsTr("Details of %1").arg(dialogs.pcName)
        acceptText: qsTr("Close")

        // As it was when the dialog opened: a change would take the selection away
        TextEdit {
            id: detailsText
            objectName: "detailsText"
            width: parent.width
            readOnly: true
            selectByMouse: true
            // Else the dialog gives the focus to its button while someone selects, and Ctrl+C with it.
            // Arrows scroll or leave it, so the keyboard selects all of it, with Ctrl+A.
            activeFocusOnTab: true
            textFormat: TextEdit.RichText
            wrapMode: TextEdit.Wrap
            color: Theme.text
            selectionColor: Theme.accent
            selectedTextColor: Theme.onAccent
            font.family: Theme.bodyFont
            font.pixelSize: 14
            Accessible.name: detailsDialog.title

            FocusRing {
                radius: Theme.radiusControl
                visible: detailsText.activeFocus
            }
        }
    }

    BusyDialog {
        id: portsDialog
        objectName: "portsDialog"
        title: qsTr("Check blocked ports")
        message: qsTr("Opossum Play is checking whether your network blocks any of the ports it needs.")
                 + "\n\n" + qsTr("This may take a few seconds…")
        onAboutToHide: portsQuestion.cancel()
    }

    KitDialog {
        id: portsResultDialog
        objectName: "portsResultDialog"
    }

    KitDialog {
        id: errorDialog

        property string retry: ""

        objectName: "errorDialog"
        acceptText: retry ? qsTr("Try again") : qsTr("OK")
        rejectText: retry ? qsTr("Close") : ""
        onAccepted: {
            if (retry === "address")
                dialogs.askForAddress(dialogs.wantedAddress)
            else if (retry === "pairing" && dialogs.withOtp)
                dialogs.pairWithOtp(dialogs.uuid)
            else if (retry === "pairing")
                dialogs.pairWithPin(dialogs.uuid)
        }

        // Not one of the dialog's own two buttons, which are what Return and Escape press
        KitButton {
            objectName: "help"
            visible: SystemProperties.hasBrowser
            text: qsTr("Help")
            onClicked: {
                errorDialog.close()
                Qt.openUrlExternally(dialogs.helpUrl)
            }
        }
    }
}
