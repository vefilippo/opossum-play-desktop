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

    function onSearchingApp() {
        waiting.title = qsTr("Loading app list...")
    }

    function onSessionCreated(appName, session) {
        var component = Qt.createComponent("StreamSegue.qml")
        var segue = component.createObject(stackView, {
            "appName": appName,
            "session": session,
            "quitAfter": true
        })
        stackView.push(segue)
    }

    function onLaunchFailed(message) {
        waiting.visible = false
        errorDialog.text = message
        errorDialog.open()
        console.error(message)
    }

    // Comes at every news of the PC until the game is gone
    function onAppQuitRequired(appName) {
        if (quitAppDialog.wasAsked) {
            return
        }
        quitAppDialog.wasAsked = true
        quitAppDialog.appName = appName
        quitAppDialog.open()
    }

    StackView.onActivated: {
        if (!launcher.isExecuted()) {
            launcher.searchingComputer.connect(onSearchingComputer)
            launcher.searchingApp.connect(onSearchingApp)
            launcher.sessionCreated.connect(onSessionCreated)
            launcher.failed.connect(onLaunchFailed)
            launcher.appQuitRequired.connect(onAppQuitRequired)
            launcher.execute(ComputerManager)
        }
    }

    KitWaiting {
        id: waiting
    }

    KitMessage {
        id: errorDialog
        title: qsTr("The stream couldn't start")
        helpUrl: window.troubleshootingUrl
        onClosed: Qt.quit()
    }

    KitDialog {
        id: quitAppDialog

        // Empty when the running game isn't in the PC's list
        property string appName : ""
        property bool wasAsked : false

        function quitApp() {
            var component = Qt.createComponent("QuitSegue.qml")
            // The launcher also hears when it fails, and onLaunchFailed() shows that
            var params = {"appName": appName, "showsError": false, "quitRunningAppFn": function() { launcher.quitRunningApp() }}
            stackView.push(component.createObject(stackView, params))
        }

        danger: true
        title: appName !== "" ? qsTr("Quit %1?").arg(appName) : qsTr("Quit the running game?")
        message: qsTr("Unsaved progress is lost.")
        acceptText: qsTr("Quit game")
        rejectText: qsTr("Cancel")
        onAccepted: quitApp()
        onRejected: Qt.quit()
    }
}
