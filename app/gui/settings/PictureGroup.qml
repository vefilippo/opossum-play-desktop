import QtQuick 2.15

import SdlGamepadKeyNavigation 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

SettingsGroup {
    id: group

    // The dialog that measures the connection. Loaded when it is asked for: it needs main.qml.
    property url speedTestDialog: "qrc:/gui/SpeedTestDialog.qml"

    // The screens of this computer, as StreamingPreferences wants them
    readonly property var screens: readScreens()

    // The functions of StreamingPreferences don't tell when their answer changes. What they answer from
    // does: a binding that calls one names it too.
    readonly property string savedResolution: StreamingPreferences.width + "x" + StreamingPreferences.height
    readonly property string savedFrameRate: [StreamingPreferences.fps, StreamingPreferences.enableFractionalRefreshRate,
                                              StreamingPreferences.customRefreshRate].join(" ")
    readonly property string bitrateReasons: [savedResolution, savedFrameRate, StreamingPreferences.enableYUV444,
                                              StreamingPreferences.unlockBitrate].join(" ")

    // With labels made in C++: Qt 6 only looks again at a binding with a qsTr() when the language changes
    readonly property var resolutions: qsTr("Resolution") && savedResolution
                                       && StreamingPreferences.resolutionChoices(screens, SystemProperties.maximumResolution)
    readonly property var frameRates: qsTr("Frames per second") && savedFrameRate
                                      && StreamingPreferences.frameRateChoices(screens)
    readonly property int recommendedKbps: bitrateReasons && StreamingPreferences.recommendedBitrate()

    readonly property var pc: page.selectedPc
    readonly property bool canTest: !!pc && pc.online && pc.paired
    // The speed test is open, and a controller sends the keys of its buttons
    property bool testing: false

    function readScreens() {
        SystemProperties.refreshDisplays()
        const found = []
        for (let i = 0; ; i++) {
            const size = SystemProperties.getNativeResolution(i)
            const rate = SystemProperties.getRefreshRate(i)
            // After the last one. A screen too large to stream has only a rate.
            if (size.width === 0 && rate === 0)
                return found
            found.push({ native: size, safeArea: SystemProperties.getSafeAreaResolution(i), refreshRate: rate })
        }
    }

    function mbps(kbps) {
        return (kbps / 1000).toLocaleString(Qt.locale(), "f", kbps % 1000 === 0 ? 0 : 1)
    }

    function testHelp() {
        if (!pc)
            return qsTr("To test the connection, choose a PC on the first screen.")
        if (!pc.online)
            return qsTr("%1 is off, so the connection can't be tested.").arg(pc.name)
        if (!pc.paired)
            return qsTr("%1 isn't paired yet, so the connection can't be tested.").arg(pc.name)
        return qsTr("Tests %1.").arg(pc.name)
    }

    function setTesting(on) {
        testing = on
        // The buttons of the speed test are Qt's: a controller reaches them with Tab and presses them with Space
        SdlGamepadKeyNavigation.setUiNavMode(on)
    }

    function testConnection() {
        const reason = testButton.focusReason
        // The dialog looks the PC up at each start, and its place in the list can change until then
        const uuid = pc.uuid
        const isListed = () => !!pc && pc.uuid === uuid
        let lastName = pc.name
        const component = Qt.createComponent(speedTestDialog)
        // It takes the focus only when told so on Qt 5. Return would then press the button behind it again.
        const dialog = component.createObject(group, {
            computerModel: pc.model,
            computerIndex: Qt.binding(() => isListed() ? pc.index : -1),
            pcName: Qt.binding(() => {
                if (isListed())
                    lastName = pc.name
                return lastName
            }),
            focus: true
        })
        if (!dialog) {
            console.warn(component.errorString())
            return
        }
        dialog.closed.connect(() => {
            // The app may be closing, and the page is gone
            if (!testButton)
                return
            setTesting(false)
            // The dialog gave it to the whole page. The PC may be off by now.
            const target = testButton.enabled ? testButton : bitrateSlider
            target.takeFocus(reason)
            dialog.destroy()
        })
        setTesting(true)
        dialog.open()
    }

    Component.onDestruction: {
        if (testing)
            setTesting(false)
    }

    title: qsTr("Picture")
    subtitle: qsTr("Higher numbers look sharper but need a faster connection.")

    // The value of a slider. As wide as the widest one: the slider beside it must not move.
    component ValueBox: Rectangle {
        property alias text: words.text
        property alias widest: measure.text

        implicitWidth: Math.ceil(measure.implicitWidth) + 2 * 14
        implicitHeight: 40
        radius: Theme.radiusControl
        color: Theme.bg
        border.color: Theme.borderStrong

        KitText {
            id: measure
            visible: false
        }

        KitText {
            id: words
            anchors.centerIn: parent
        }
    }

    ResolutionDialog { id: resolutionDialog }
    FrameRateDialog { id: frameRateDialog }

    KitCard {
        KitRow {
            objectName: "resolutionRow"
            title: qsTr("Resolution")
            help: qsTr("Native matches the screen you're on.")

            KitChoice {
                objectName: "resolution"
                options: group.resolutions
                value: group.savedResolution && StreamingPreferences.currentResolutionChoice(group.resolutions)
                onChosen: (value) => {
                    if (value === "custom") {
                        resolutionDialog.open()
                        return
                    }
                    const entry = group.resolutions.find(entry => entry.value === value)
                    StreamingPreferences.setResolution(entry.width, entry.height)
                }
            }
        }

        KitRow {
            objectName: "frameRateRow"
            title: qsTr("Frames per second")
            help: qsTr("60 is smooth for most games.")

            KitChoice {
                objectName: "frameRate"
                options: group.frameRates
                value: group.savedFrameRate && StreamingPreferences.currentFrameRateChoice(group.frameRates)
                onChosen: (value) => {
                    if (value === "custom")
                        frameRateDialog.open()
                    else
                        StreamingPreferences.setFrameRate(group.frameRates.find(entry => entry.value === value).fps)
                }
            }
        }

        Column {
            width: parent.width

            KitRow {
                id: bitrateRow
                objectName: "bitrateKbpsRow"
                title: qsTr("Bitrate")
                help: qsTr("Lower it if the picture stutters.") + "\n" + group.testHelp()

                KitSlider {
                    id: bitrateSlider
                    objectName: "bitrateKbps"
                    from: 500
                    to: StreamingPreferences.unlockBitrate ? StreamingPreferences.unlockedBitrateLimitKbps
                                                         : StreamingPreferences.bitrateLimitKbps
                    step: 500
                    value: StreamingPreferences.bitrateKbps
                    onMoved: (value) => StreamingPreferences.setBitrateByHand(value)
                    onDraggedChanged: recommendedLine.follow()
                }

                ValueBox {
                    objectName: "bitrateText"
                    text: qsTr("%1 Mbps").arg(group.mbps(StreamingPreferences.bitrateKbps))
                    widest: qsTr("%1 Mbps").arg(group.mbps(888800))
                }

                KitButton {
                    id: testButton
                    objectName: "testConnection"
                    text: qsTr("Test connection")
                    enabled: group.canTest
                    onClicked: group.testConnection()
                }
            }

            // Not in the row, where it would push the slider away while it is dragged
            Item {
                id: recommendedLine

                readonly property bool wanted: StreamingPreferences.bitrateKbps !== group.recommendedKbps

                // Comes and goes only when the slider is let go: the rows below must not jump meanwhile
                function follow() {
                    if (!bitrateSlider.dragged)
                        visible = wanted
                }

                width: parent.width
                height: recommendedButton.height + bitrateRow.margin
                onWantedChanged: follow()
                Component.onCompleted: follow()

                KitButton {
                    id: recommendedButton
                    visible: recommendedLine.wanted
                    objectName: "useRecommendedBitrate"
                    x: bitrateRow.stacked ? 0 : parent.width - width
                    text: qsTr("Use the recommended %1 Mbps").arg(group.mbps(group.recommendedKbps))
                    onClicked: {
                        // It hides then
                        bitrateSlider.takeFocus(focusReason)
                        StreamingPreferences.useRecommendedBitrate()
                    }
                }
            }
        }

        KitRow {
            objectName: "windowModeRow"
            visible: SystemProperties.hasDesktopEnvironment
            title: qsTr("Window")
            help: qsTr("How the game opens on this screen.") + " "
                  + (StreamingPreferences.recommendedFullScreenMode === StreamingPreferences.WM_FULLSCREEN
                     ? qsTr("Full screen works best on this computer.") : qsTr("Borderless works best on this computer."))

            KitChoice {
                objectName: "windowMode"
                enabled: !SystemProperties.rendererAlwaysFullScreen
                options: [
                    { label: qsTr("Full screen"), value: StreamingPreferences.WM_FULLSCREEN },
                    { label: qsTr("Borderless"), value: StreamingPreferences.WM_FULLSCREEN_DESKTOP },
                    { label: qsTr("Window"), value: StreamingPreferences.WM_WINDOWED }
                ]
                value: StreamingPreferences.windowMode
                onChosen: (value) => StreamingPreferences.windowMode = value
            }
        }

        KitRow {
            objectName: "enableHdrRow"
            title: qsTr("HDR")
            help: SystemProperties.supportsHdr ? qsTr("Only on HDR screens, with a game that supports it.")
                                               : qsTr("This computer can't show HDR.")

            KitSwitch {
                objectName: "enableHdr"
                enabled: SystemProperties.supportsHdr
                checked: enabled && StreamingPreferences.enableHdr
                onToggled: (on) => StreamingPreferences.enableHdr = on
            }
        }
    }

    KitCard {
        KitRow {
            objectName: "enableVsyncRow"
            title: qsTr("V-Sync")
            help: qsTr("Off lowers the delay, but the picture can tear.")

            KitSwitch {
                objectName: "enableVsync"
                checked: StreamingPreferences.enableVsync
                onToggled: (on) => StreamingPreferences.enableVsync = on
            }
        }

        KitRow {
            objectName: "framePacingRow"
            title: qsTr("Frame pacing")
            help: qsTr("Smooths out small stutters.")

            KitSwitch {
                objectName: "framePacing"
                enabled: StreamingPreferences.enableVsync
                checked: enabled && StreamingPreferences.framePacing
                onToggled: (on) => StreamingPreferences.framePacing = on
            }
        }

        KitRow {
            objectName: "useVirtualDisplayRow"
            title: qsTr("Virtual display")
            help: qsTr("The PC creates a screen just for this stream. Needs Apollo.")

            KitSwitch {
                objectName: "useVirtualDisplay"
                checked: StreamingPreferences.useVirtualDisplay
                onToggled: (on) => StreamingPreferences.useVirtualDisplay = on
            }
        }

        KitRow {
            objectName: "enableResolutionScalingRow"
            title: qsTr("Resolution scaling")
            help: qsTr("Renders at another size, then fits it to your screen. Needs Apollo.")

            KitSwitch {
                objectName: "enableResolutionScaling"
                checked: StreamingPreferences.enableResolutionScaling
                onToggled: (on) => StreamingPreferences.enableResolutionScaling = on
            }
        }

        KitRow {
            objectName: "resolutionScaleFactorRow"
            visible: StreamingPreferences.enableResolutionScaling
            title: qsTr("Scale")

            KitSlider {
                objectName: "resolutionScaleFactor"
                from: 50
                to: 200
                step: 5
                value: StreamingPreferences.resolutionScaleFactor
                onMoved: (value) => StreamingPreferences.resolutionScaleFactor = value
            }

            ValueBox {
                objectName: "scaleText"
                text: qsTr("%1%").arg(StreamingPreferences.resolutionScaleFactor)
                widest: qsTr("%1%").arg(888)
            }
        }
    }
}
