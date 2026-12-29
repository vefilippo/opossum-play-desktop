import QtQuick 2.15
import QtQuick.Controls 2.2

import ComputerManager 1.0

import "qrc:/gui/kit"

Item {
    // No other page, such as Settings, can be opened over this one
    readonly property bool mustStay: true

    function onSearchingComputer() {
        waiting.title = qsTr("Establishing connection to PC...")
    }

    function onPairing(pcName, pin) {
        waiting.title = qsTr("Pair with %1").arg(pcName)
        waiting.detail = qsTr("Enter this PIN on the PC.")
        waiting.code = pin
    }

    function onFailed(message) {
        waiting.visible = false
        errorDialog.text = message
        errorDialog.open()
    }

    function onSuccess(appName) {
        waiting.visible = false
        pairCompleteDialog.open()
    }

    // Allow user to back out of pairing
    Keys.onEscapePressed: {
        Qt.quit()
    }
    Keys.onBackPressed: {
        Qt.quit()
    }
    Keys.onCancelPressed: {
        Qt.quit()
    }

    StackView.onActivated: {
        if (!launcher.isExecuted()) {
            launcher.searchingComputer.connect(onSearchingComputer)
            launcher.pairing.connect(onPairing)
            launcher.failed.connect(onFailed)
            launcher.success.connect(onSuccess)
            launcher.execute(ComputerManager)
        }
    }

    KitWaiting {
        id: waiting
    }

    KitMessage {
        id: errorDialog
        title: qsTr("Pairing")
        helpUrl: window.troubleshootingUrl
        onClosed: Qt.quit()
    }

    KitMessage {
        id: pairCompleteDialog
        title: qsTr("Paired")
        text: qsTr("Pairing completed successfully")
        onClosed: Qt.quit()
    }
}
