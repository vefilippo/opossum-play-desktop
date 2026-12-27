import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import QtQuick.Controls.Material 2.2

import ComputerManager 1.0
import AutoUpdateChecker 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
import SdlGamepadKeyNavigation 1.0

import "qrc:/gui/kit"
import "qrc:/gui/kit/KitFocus.js" as Focus

ApplicationWindow {
    property bool pollingActive: false

    // The version that can be downloaded, or "", and where
    property string updateVersion: ""
    property string updateUrl: ""

    id: window
    width: 1280
    height: 600

    // This function runs prior to creation of the initial StackView item
    function doEarlyInit() {
        // The Material style of Qt 6.5 and later has other colors. The pages of a stream
        // and the dialogs that aren't in the kit's style yet keep the grey of the older one.
        if (SystemProperties.usesMaterial3Theme) {
            Material.background = "#303030"
        }

        SdlGamepadKeyNavigation.enable()
    }

    Component.onCompleted: {
        // Show the window according to the user's preferences
        if (SystemProperties.hasDesktopEnvironment) {
            if (StreamingPreferences.uiDisplayMode == StreamingPreferences.UI_MAXIMIZED) {
                window.showMaximized()
            }
            else if (StreamingPreferences.uiDisplayMode == StreamingPreferences.UI_FULLSCREEN) {
                window.showFullScreen()
            }
            else {
                window.show()
            }
        } else {
            window.showFullScreen()
        }

        // Display any modal dialogs for configuration warnings
        if (SystemProperties.isWow64) {
            wow64Dialog.open()
        }
        else if (!SystemProperties.hasHardwareAcceleration && StreamingPreferences.videoDecoderSelection !== StreamingPreferences.VDS_FORCE_SOFTWARE) {
            if (SystemProperties.isRunningXWayland) {
                xWaylandDialog.open()
            }
            else {
                noHwDecoderDialog.open()
            }
        }

        if (SystemProperties.unmappedGamepads) {
            unmappedGamepadDialog.unmappedGamepads = SystemProperties.unmappedGamepads
            unmappedGamepadDialog.open()
        }

        AutoUpdateChecker.start()
    }

    Connections {
        target: AutoUpdateChecker
        // The signal is called onUpdateAvailable
        function onOnUpdateAvailable(version, url) {
            window.updateUrl = url
            window.updateVersion = version
        }
    }

    StackView {
        id: stackView
        anchors.fill: parent
        focus: true

        Component.onCompleted: {
            // Perform our early initialization before constructing
            // the initial view and pushing it to the StackView
            doEarlyInit()
            push(initialView)
            if (isHome(currentItem)) {
                currentItem.updateVersion = Qt.binding(function() { return window.updateVersion })
                currentItem.settingsRequested.connect(openSettings)
                currentItem.helpRequested.connect(openHelp)
                currentItem.updateRequested.connect(openUpdate)
            }
        }

        onCurrentItemChanged: {
            // Ensure focus travels to the next view when going back
            if (currentItem) {
                Focus.give(currentItem, Qt.OtherFocusReason)
            }
        }

        function leave(event) {
            // A key that is held down leaves one page only
            if (event.isAutoRepeat) {
                return
            }

            if (depth > 1) {
                pop()
            }
            else {
                quitConfirmationDialog.open()
            }
        }

        Keys.onEscapePressed: (event) => leave(event)
        Keys.onBackPressed: (event) => leave(event)

        Keys.onMenuPressed: {
            openSettings()
        }

        // This is a keypress we've reserved for letting the
        // SdlGamepadKeyNavigation object tell us to show settings
        // when Menu is consumed by a focused control.
        Keys.onHangupPressed: {
            openSettings()
        }
    }

    // This timer keeps us polling for 5 minutes of inactivity
    // to allow the user to work with Moonlight on a second display
    // while dealing with configuration issues. This will ensure
    // machines come online even if the input focus isn't on Moonlight.
    Timer {
        id: inactivityTimer
        interval: 5 * 60000
        onTriggered: {
            if (!active && pollingActive) {
                ComputerManager.stopPollingAsync()
                pollingActive = false
            }
        }
    }

    onVisibleChanged: {
        // When we become invisible while streaming is going on,
        // stop polling immediately.
        if (!visible) {
            inactivityTimer.stop()

            if (pollingActive) {
                ComputerManager.stopPollingAsync()
                pollingActive = false
            }
        }
        else if (active) {
            // When we become visible and active again, start polling
            inactivityTimer.stop()

            // Restart polling if it was stopped
            if (!pollingActive) {
                ComputerManager.startPolling()
                pollingActive = true
            }
        }

        // Poll for gamepad input only when the window is in focus
        SdlGamepadKeyNavigation.notifyWindowFocus(visible && active)
    }

    onActiveChanged: {
        if (active) {
            // Stop the inactivity timer
            inactivityTimer.stop()

            // Restart polling if it was stopped
            if (!pollingActive) {
                ComputerManager.startPolling()
                pollingActive = true
            }
        }
        else {
            // Start the inactivity timer to stop polling
            // if focus does not return within a few minutes.
            inactivityTimer.restart()
        }

        // Poll for gamepad input only when the window is in focus
        SdlGamepadKeyNavigation.notifyWindowFocus(visible && active)
    }

    // Workaround for lack of instanceof in Qt 5.9.
    //
    // Based on https://stackoverflow.com/questions/13923794/how-to-do-a-is-a-typeof-or-instanceof-in-qml
    function qmltypeof(obj, className) { // QtObject, string -> bool
        // className plus "(" is the class instance without modification
        // className plus "_QML" is the class instance with user-defined properties
        var str = obj.toString();
        return str.startsWith(className + "(") || str.startsWith(className + "_QML");
    }

    function openHelp()
    {
        if (SystemProperties.hasBrowser) {
            Qt.openUrlExternally("https://github.com/vefilippo/pheme/blob/publish/docs/help.md")
        }
    }

    function openUpdate()
    {
        if (SystemProperties.hasBrowser) {
            Qt.openUrlExternally(updateUrl)
        }
    }

    // Pages with "mustStay" must not be left for another one
    function canLeave()
    {
        return !stackView.currentItem || !stackView.currentItem.mustStay
    }

    // The first page, unless the app was started from the command line
    function home()
    {
        var first = stackView.get(0)
        return isHome(first) ? first : null
    }

    function openSettings()
    {
        // Not over a stream that starts or a game that quits: that page would be closed in the place
        // of Settings, or quit the game a second time
        if (!canLeave()) {
            return
        }

        var existingPage = stackView.find(function(item, index) {
            return isSettings(item)
        })

        if (existingPage !== null) {
            stackView.pop(existingPage)
            return
        }

        var page = stackView.push("qrc:/gui/settings/SettingsPage.qml",
                                  { selectedPc: Qt.binding(function() {
                                      var page = home()
                                      return page ? page.selectedPc : null
                                  }) })
        page.back.connect(function() {
            // Not again while it slides out
            if (stackView.currentItem === page) {
                stackView.pop()
            }
        })
    }

    function isSettings(item)
    {
        return !!item && qmltypeof(item, "SettingsPage")
    }

    function isHome(item)
    {
        return !!item && qmltypeof(item, "HomePage")
    }

    Shortcut {
        sequence: StandardKey.New
        onActivated: {
            var page = home()
            if (page && canLeave()) {
                page.addConsole()
            }
        }
    }

    Shortcut {
        sequence: StandardKey.HelpContents
        onActivated: openHelp()
    }

    Shortcut {
        id: settingsShortcut
        sequence: StandardKey.Preferences
        onActivated: openSettings()
    }

    ErrorMessageDialog {
        id: noHwDecoderDialog
        text: qsTr("No functioning hardware accelerated video decoder was detected by Pheme. " +
                   "Your streaming performance may be severely degraded in this configuration.")
        helpText: qsTr("Click the Help button for more information on solving this problem.")
        helpUrl: "https://github.com/vefilippo/pheme/blob/publish/docs/help.md#hardware-decoding"
    }

    ErrorMessageDialog {
        id: xWaylandDialog
        text: qsTr("Hardware acceleration doesn't work on XWayland. Continuing on XWayland may result in poor streaming performance. " +
                   "Try running with QT_QPA_PLATFORM=wayland or switch to X11.")
        helpText: qsTr("Click the Help button for more information.")
        helpUrl: "https://github.com/vefilippo/pheme/blob/publish/docs/help.md#hardware-decoding"
    }

    NavigableMessageDialog {
        id: wow64Dialog
        standardButtons: Dialog.Ok | Dialog.Cancel
        text: qsTr("This version of Pheme isn't optimized for your PC. Please download the '%1' version of Pheme for the best streaming performance.").arg(SystemProperties.friendlyNativeArchName)
        onAccepted: {
            Qt.openUrlExternally("https://github.com/vefilippo/pheme/releases");
        }
    }

    ErrorMessageDialog {
        id: unmappedGamepadDialog
        property string unmappedGamepads : ""
        text: qsTr("Pheme detected gamepads without a mapping:") + "\n" + unmappedGamepads
        helpTextSeparator: "\n\n"
        helpText: qsTr("Click the Help button for information on how to map your gamepads.")
        helpUrl: "https://github.com/vefilippo/pheme/blob/publish/docs/help.md#gamepad-mapping"
    }

    // This dialog appears when quitting via keyboard or gamepad button
    KitDialog {
        id: quitConfirmationDialog
        title: qsTr("Quit Opossum Play?")
        acceptText: qsTr("Quit")
        rejectText: qsTr("Cancel")
        onAccepted: Qt.quit()
    }

    // HACK: This belongs in StreamSegue but keeping a dialog around after the parent
    // dies can trigger bugs in Qt 5.12 that cause the app to crash. For now, we will
    // host this dialog in a QML component that is never destroyed.
    //
    // It opens when the page of the stream has just been left, and stays open over the
    // home page.
    ErrorMessageDialog {
        id: streamSegueErrorDialog

        property bool quitAfter: false

        onClosed: {
            if (quitAfter) {
                Qt.quit()
            }

            // StreamSegue assumes its dialog will be re-created each time we
            // start streaming, so fake it by wiping out the text each time.
            text = ""
        }
    }
}
