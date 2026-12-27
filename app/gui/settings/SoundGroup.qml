import QtQuick 2.15

import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

SettingsGroup {
    title: qsTr("Sound and microphone")

    Component.onCompleted: StreamingPreferences.refreshMicrophoneDevices()

    KitCard {
        KitRow {
            objectName: "audioConfigRow"
            title: qsTr("Speakers")

            KitChoice {
                objectName: "audioConfig"
                options: [
                    { label: qsTr("Stereo"), value: StreamingPreferences.AC_STEREO },
                    { label: qsTr("5.1"), value: StreamingPreferences.AC_51_SURROUND },
                    { label: qsTr("7.1"), value: StreamingPreferences.AC_71_SURROUND }
                ]
                value: StreamingPreferences.audioConfig
                onChosen: (value) => StreamingPreferences.audioConfig = value
            }
        }

        KitRow {
            objectName: "playAudioOnHostRow"
            title: qsTr("Silence the PC's own speakers")
            help: qsTr("Restart the game for this to take effect.")

            KitSwitch {
                objectName: "playAudioOnHost"
                checked: !StreamingPreferences.playAudioOnHost
                onToggled: (on) => StreamingPreferences.playAudioOnHost = !on
            }
        }

        KitRow {
            objectName: "muteOnFocusLossRow"
            visible: SystemProperties.hasDesktopEnvironment
            title: qsTr("Mute when another window is in front")

            KitSwitch {
                objectName: "muteOnFocusLoss"
                checked: StreamingPreferences.muteOnFocusLoss
                onToggled: (on) => StreamingPreferences.muteOnFocusLoss = on
            }
        }
    }

    KitCard {
        KitRow {
            objectName: "enableMicrophoneRow"
            title: qsTr("Send my microphone")
            help: qsTr("The PC needs an Apollo version that supports it. Ctrl+%1+Shift+K turns it off and on while you play.").arg(altKey)

            KitSwitch {
                objectName: "enableMicrophone"
                checked: StreamingPreferences.enableMicrophone
                onToggled: (on) => {
                    StreamingPreferences.enableMicrophone = on
                    StreamingPreferences.refreshMicrophoneMonitor()
                }
            }
        }

        KitRow {
            objectName: "microphoneDeviceRow"
            visible: StreamingPreferences.enableMicrophone
            title: qsTr("Microphone")

            KitSelect {
                objectName: "microphoneDevice"
                // The saved device is in the list even when it isn't there to be opened
                options: [{ label: qsTr("System default"), value: "" }].concat(
                    Array.from(StreamingPreferences.microphoneDevices, name => ({
                        label: StreamingPreferences.microphoneDeviceMissing && name === StreamingPreferences.microphoneDevice
                               ? qsTr("%1 (not connected)").arg(name) : name,
                        value: name
                    })))
                value: StreamingPreferences.microphoneDevice
                onChosen: (value) => {
                    StreamingPreferences.microphoneDevice = value
                    // A device that is gone leaves the list once it isn't the saved one
                    StreamingPreferences.refreshMicrophoneDevices()
                    StreamingPreferences.refreshMicrophoneMonitor()
                }
            }
        }

        KitRow {
            objectName: "microphoneMonitorLevelRow"
            visible: StreamingPreferences.enableMicrophone
            title: qsTr("Level")
            // The status, then what the bar says. A problem is not followed by a request to speak.
            help: [StreamingPreferences.microphoneMonitorStatus,
                   StreamingPreferences.microphoneMonitorSignalDetected ? qsTr("I can hear you.")
                   : StreamingPreferences.microphoneMonitorProblem ? ""
                   : qsTr("Say something: the bar should move.")].filter(words => words).join(" ")

            KitMeter {
                objectName: "microphoneMonitorLevel"
                level: StreamingPreferences.microphoneMonitorLevel
                active: StreamingPreferences.microphoneMonitorSignalDetected
            }
        }
    }
}
