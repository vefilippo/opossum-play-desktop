import QtQuick 2.15
import QtQuick.Controls 2.2

import ComputerManager 1.0
import Session 1.0

import "qrc:/gui/kit"

Item {
    // No other page, such as Settings, can be opened over this one
    readonly property bool mustStay: true

    function onSearchingComputer() {
        waiting.title = qsTr("Establishing connection to PC...")
    }

    function onQuittingApp() {
        waiting.title = qsTr("Quitting app...")
    }

    function onFailure(message) {
        waiting.visible = false
        errorDialog.text = message
        errorDialog.open()
    }

    StackView.onActivated: {
        if (!launcher.isExecuted()) {
            launcher.searchingComputer.connect(onSearchingComputer)
            launcher.quittingApp.connect(onQuittingApp)
            launcher.failed.connect(onFailure)
            launcher.execute(ComputerManager)
        }
    }

    KitWaiting {
        id: waiting
    }

    KitMessage {
        id: errorDialog
        title: qsTr("The game wasn't quit")
        helpUrl: window.troubleshootingUrl
        onClosed: Qt.quit()
    }
}
