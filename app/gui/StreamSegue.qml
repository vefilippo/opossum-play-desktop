import QtQuick 2.15
import QtQuick.Controls 2.2

import SdlGamepadKeyNavigation 1.0
import Session 1.0

import "qrc:/gui/kit"

Item {
    // No other page, such as Settings, can be opened over this one
    readonly property bool mustStay: true

    property Session session
    property string appName
    property bool isResume : false
    property bool quitAfter : false
    // The keys have other names there
    property bool isMac : Qt.platform.os === "osx"

    function stageStarting(stage)
    {
        // The stage's own name is only for the log and for the error
        waiting.detail = qsTr("Connecting to the PC…")
    }

    function stageFailed(stage, errorCode, failingPorts)
    {
        // Display the error dialog after Session::exec() returns
        streamSegueErrorDialog.text = qsTr("Starting %1 failed: Error %2").arg(stage).arg(errorCode)

        if (failingPorts) {
            streamSegueErrorDialog.text += "\n\n" + qsTr("Check your firewall and port forwarding rules for port(s): %1").arg(failingPorts)
        }
    }

    function connectionStarted()
    {
        // Hide the UI contents so the user doesn't
        // see them briefly when we pop off the StackView
        waiting.visible = false
        streamSegueErrorDialog.started = true

        // Hide the window now that streaming has begun
        window.visible = false
    }

    function displayLaunchError(text)
    {
        // Display the error dialog after Session::exec() returns
        streamSegueErrorDialog.text = text
        console.error(text)
    }

    function displayLaunchWarning(text)
    {
        waiting.warning = text
        warningTimer.restart()
        console.warn(text)
    }

    function quitStarting()
    {
        // Avoid the push transition animation
        var component = Qt.createComponent("QuitSegue.qml")
        stackView.replace(stackView.currentItem, component.createObject(stackView, {"appName": appName}), StackView.Immediate)

        // Show the Qt window again to show quit segue
        window.visible = true
    }

    function sessionFinished(portTestResult)
    {
        if (portTestResult !== 0 && portTestResult !== -1 && streamSegueErrorDialog.text) {
            streamSegueErrorDialog.text += "\n\n" + qsTr("This PC's Internet connection is blocking Opossum Play. Streaming over the Internet may not work while connected to this network.")
        }

        // Re-enable GUI gamepad usage now
        SdlGamepadKeyNavigation.enable()

        if (quitAfter) {
            if (streamSegueErrorDialog.text) {
                // This page stays behind the dialog
                waiting.visible = false

                // The window is still hidden if the stream had started
                window.visible = true

                // Quit when the error dialog is acknowledged
                streamSegueErrorDialog.quitAfter = quitAfter
                streamSegueErrorDialog.open()
            }
            else {
                // Quit immediately
                Qt.quit()
            }
        } else {
            // Exit this view
            stackView.pop()

            // Show the Qt window again after streaming
            window.visible = true

            // Display any launch errors. We do this after
            // the Qt UI is visible again to prevent losing
            // focus on the dialog which would impact gamepad
            // users.
            if (streamSegueErrorDialog.text) {
                streamSegueErrorDialog.quitAfter = quitAfter
                streamSegueErrorDialog.open()
            }
        }
    }

    function sessionReadyForDeletion()
    {
        // Garbage collect the Session object since it's pretty heavyweight
        // and keeps other libraries (like SDL_TTF) around until it is deleted.
        session = null
        gc()
    }

    StackView.onDeactivating: {
        // Re-enable GUI gamepad usage now
        SdlGamepadKeyNavigation.enable()
    }

    StackView.onActivated: {
        // Hook up our signals
        session.stageStarting.connect(stageStarting)
        session.stageFailed.connect(stageFailed)
        session.connectionStarted.connect(connectionStarted)
        session.displayLaunchError.connect(displayLaunchError)
        session.displayLaunchWarning.connect(displayLaunchWarning)
        session.quitStarting.connect(quitStarting)
        session.sessionFinished.connect(sessionFinished)
        session.readyForDeletion.connect(sessionReadyForDeletion)

        streamSegueErrorDialog.started = false

        // Kick off the stream
        spinnerTimer.start()
        streamLoader.active = true
    }

    Timer {
        id: spinnerTimer

        // Display the spinner appearance a bit to allow us to reach
        // the code in Session.exec() that pumps the event loop.
        // If we display it immediately, it will briefly hang in the
        // middle of the animation on Windows, which looks very
        // obviously broken.
        interval: 100
        onTriggered: waiting.running = true
    }

    Timer {
        id: warningTimer

        // Just shorter than how long Session waits for each warning
        // to be read, so that it is gone before Session continues.
        interval: 3000
        onTriggered: waiting.warning = ""
    }

    Loader {
        id: streamLoader
        active: false
        asynchronous: true

        onLoaded: {
            // Set the hint text. We do this here rather than
            // in the KitWaiting itself to synchronize
            // with Session.exec() which requires no concurrent
            // gamepad usage.
            var hasGamepad = SdlGamepadKeyNavigation.getConnectedGamepads() > 0
            var keysHeld = isMac ? qsTr("Control+Option+Shift+") : qsTr("Ctrl+Alt+Shift+")
            var leaveKeys = hasGamepad ? qsTr("Start+Select+L1+R1") : keysHeld + "Q"
            waiting.hint = session.hasStreamMenu
                    ? qsTr("Stream menu: %1 · Leave the game: %2")
                        .arg(hasGamepad ? qsTr("Select+L1+R1+Y") : keysHeld + "\\").arg(leaveKeys)
                    : qsTr("Leave the game: %1").arg(leaveKeys)

            // Stop GUI gamepad usage now
            SdlGamepadKeyNavigation.disable()

            // Garbage collect QML stuff before we start streaming,
            // since we'll probably be streaming for a while and we
            // won't be able to GC during the stream.
            gc()

            // Run the streaming session to completion
            session.exec(window)
        }

        sourceComponent: Item {}
    }

    KitWaiting {
        id: waiting
        running: false
        title: isResume ? qsTr("Resuming %1...").arg(appName) : qsTr("Starting %1...").arg(appName)
    }
}
