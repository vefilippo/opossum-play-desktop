import QtQuick 2.15
import QtQuick.Window 2.15

import ComputerManager 1.0

import "qrc:/gui/kit"

// What is asked one after the other to export or import the credential file. With its passphrase the
// file gives full access to the owner's PCs: the passphrase goes to ComputerManager and nowhere else.
Item {
    id: dialogs

    // False where the system's file dialog is missing
    readonly property bool available: fileDialog.status === Loader.Ready

    property bool exporting: true
    // The button that started it, and how it had the focus
    property Item opener: null
    property int openerReason: Qt.OtherFocusReason

    // Not while the system's dialog is open: it may leave the buttons working, and the file chosen
    // for one would be used for the other
    function exportFile(button) {
        if (fileDialog.item.visible)
            return
        start(button, true)
        chooseFile()
    }

    function importFile(button) {
        if (fileDialog.item.visible)
            return
        start(button, false)
        importWarning.open()
    }

    function start(button, isExport) {
        opener = button
        openerReason = button.focusReason
        exporting = isExport
    }

    function chooseFile() {
        fileDialog.item.saving = exporting
        fileDialog.item.open()
    }

    // A KitDialog gives the focus back by itself, but not when it was opened while the system's dialog
    // still had it: the window has no focused control then
    function giveFocusBack() {
        opener.takeFocus(openerReason)
    }

    function finish(passphrase) {
        const file = fileDialog.item.file
        const error = exporting ? ComputerManager.exportCredentialFile(file, passphrase)
                                : ComputerManager.importCredentialFile(file, passphrase)
        if (error) {
            errorDialog.message = error
            errorDialog.open()
        } else if (exporting) {
            doneDialog.open()
        } else {
            restartDialog.open()
        }
    }

    objectName: "credentialDialogs"
    visible: false

    Loader {
        id: fileDialog
        objectName: "fileDialog"
        source: "CredentialFileDialog.qml"
        // From inside a Loader it doesn't find the window it belongs to
        onLoaded: item.parentWindow = Qt.binding(() => dialogs.Window.window)
    }

    Connections {
        target: fileDialog.item
        function onAccepted() {
            dialogs.giveFocusBack()
            passphraseDialog.open()
        }
        function onRejected() { dialogs.giveFocusBack() }
    }

    KitDialog {
        id: importWarning
        objectName: "importWarning"
        title: qsTr("Import a credential file?")
        message: qsTr("Importing replaces this device's identity. PCs you paired only from this device will need pairing again.")
        acceptText: qsTr("Choose a file")
        rejectText: qsTr("Cancel")
        // Starts on Cancel
        danger: true
        onAccepted: dialogs.chooseFile()
    }

    KitDialog {
        id: passphraseDialog

        function clear() {
            // Unlike clear(), this also empties the undo history
            passphrase.text = ""
            repeatPassphrase.text = ""
        }

        objectName: "passphraseDialog"
        title: dialogs.exporting ? qsTr("Choose a passphrase") : qsTr("Enter the passphrase")
        message: dialogs.exporting ? qsTr("At least 8 characters. Anyone with the file and this passphrase has full access to your PCs. You will need it on every device you import the file on.")
                                   : qsTr("The one chosen when the credential file was saved.")
        acceptText: dialogs.exporting ? qsTr("Export") : qsTr("Import")
        rejectText: qsTr("Cancel")
        acceptEnabled: dialogs.exporting ? passphrase.text.length >= 8 && passphrase.text === repeatPassphrase.text
                                         : passphrase.text.length > 0
        // It closes before it says "accepted", which still needs the text
        onClosed: Qt.callLater(clear)
        onAccepted: {
            const typed = passphrase.text
            clear()
            dialogs.giveFocusBack()
            dialogs.finish(typed)
        }
        onRejected: dialogs.giveFocusBack()

        KitField {
            id: passphrase
            objectName: "passphrase"
            width: parent.width
            password: true
            placeholder: qsTr("Passphrase")
            onAccepted: passphraseDialog.accept()
        }

        KitField {
            id: repeatPassphrase
            objectName: "repeatPassphrase"
            width: parent.width
            visible: dialogs.exporting
            password: true
            placeholder: qsTr("Repeat the passphrase")
            onAccepted: passphraseDialog.accept()
        }
    }

    KitDialog {
        id: errorDialog
        objectName: "errorDialog"
        title: dialogs.exporting ? qsTr("The file wasn't exported") : qsTr("The file wasn't imported")
    }

    KitDialog {
        id: doneDialog
        objectName: "doneDialog"
        title: qsTr("Credential file saved")
        message: qsTr("Keep it private.")
    }

    KitDialog {
        id: restartDialog
        objectName: "restartDialog"
        title: qsTr("Restart needed")
        message: qsTr("The credential file was imported. Restart Opossum Play to use it. Quit now?")
        acceptText: qsTr("Quit now")
        rejectText: qsTr("Later")
        onAccepted: Qt.quit()
    }
}
