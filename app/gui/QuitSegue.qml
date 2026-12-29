import QtQuick 2.15
import QtQuick.Controls 2.2

import ComputerManager 1.0
import Session 1.0

import "qrc:/gui/kit"

Item {
    // No other page, such as Settings, can be opened over this one
    readonly property bool mustStay: true

    // Empty when the running game isn't in the PC's list
    property string appName
    property var quitRunningAppFn
    property Session nextSession : null
    property string nextAppName : ""
    // Not when whoever opened this page says itself what went wrong
    property bool showsError : true

    function quitAppCompleted(error)
    {
        // If we're supposed to launch another game after this, do so now
        if (error === undefined && nextSession !== null) {
            var component = Qt.createComponent("StreamSegue.qml")
            var segue = component.createObject(stackView, {"appName": nextAppName, "session": nextSession})
            stackView.replace(segue)
        }
        else {
            // Exit this view
            stackView.pop()

            // Display a failed dialog if we got an error. The page before has the
            // focus by now, and gets it back when the dialog closes.
            if (error !== undefined && showsError) {
                errorDialog.text = error
                errorDialog.open()
                console.error(error)
            }
        }
    }

    StackView.onActivated: {
        // Connect the quit completion signal
        ComputerManager.quitAppCompleted.connect(quitAppCompleted)

        // Start the quit operation if requested
        if (quitRunningAppFn) {
            quitRunningAppFn()
        }
    }

    StackView.onDeactivating: {
        // Disconnect the signal
        ComputerManager.quitAppCompleted.disconnect(quitAppCompleted)
    }

    KitWaiting {
        title: appName !== "" ? qsTr("Quitting %1...").arg(appName) : qsTr("Quitting the game...")
    }

    // Stays open over the page before, when this one is gone
    KitMessage {
        id: errorDialog
        title: appName !== "" ? qsTr("%1 wasn't quit").arg(appName) : qsTr("The game wasn't quit")
        helpUrl: window.troubleshootingUrl
        page: stackView.currentItem
    }
}
