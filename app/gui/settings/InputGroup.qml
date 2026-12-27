import QtQuick 2.15

import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

SettingsGroup {
    title: qsTr("Mouse and keyboard")

    KitCard {
        KitRow {
            objectName: "absoluteMouseModeRow"
            title: qsTr("Mouse is for")
            help: qsTr("Desktop leaves your cursor free, without locking it to the game. Ctrl+%1+Shift+M switches while you play.").arg(altKey)

            KitChoice {
                objectName: "absoluteMouseMode"
                options: [{ label: qsTr("Games"), value: false }, { label: qsTr("Desktop"), value: true }]
                value: StreamingPreferences.absoluteMouseMode
                onChosen: (value) => StreamingPreferences.absoluteMouseMode = value
            }
        }

        KitRow {
            objectName: "captureSysKeysModeRow"
            title: qsTr("Send shortcuts like %1+Tab to the PC").arg(altKey)

            KitChoice {
                objectName: "captureSysKeysMode"
                // Without a desktop environment they are always sent, whatever is stored
                enabled: SystemProperties.hasDesktopEnvironment
                options: [
                    { label: qsTr("Never"), value: StreamingPreferences.CSK_OFF },
                    { label: qsTr("In full screen"), value: StreamingPreferences.CSK_FULLSCREEN },
                    { label: qsTr("Always"), value: StreamingPreferences.CSK_ALWAYS }
                ]
                value: SystemProperties.hasDesktopEnvironment ? StreamingPreferences.captureSysKeysMode
                                                              : StreamingPreferences.CSK_ALWAYS
                onChosen: (value) => StreamingPreferences.captureSysKeysMode = value
            }
        }

        KitRow {
            objectName: "swapMouseButtonsRow"
            title: qsTr("Swap left and right buttons")

            KitSwitch {
                objectName: "swapMouseButtons"
                checked: StreamingPreferences.swapMouseButtons
                onToggled: (on) => StreamingPreferences.swapMouseButtons = on
            }
        }

        KitRow {
            objectName: "reverseScrollDirectionRow"
            title: qsTr("Reverse scrolling")

            KitSwitch {
                objectName: "reverseScrollDirection"
                checked: StreamingPreferences.reverseScrollDirection
                onToggled: (on) => StreamingPreferences.reverseScrollDirection = on
            }
        }

        KitRow {
            objectName: "absoluteTouchModeRow"
            title: qsTr("Use the touchscreen as a trackpad")

            KitSwitch {
                objectName: "absoluteTouchMode"
                checked: !StreamingPreferences.absoluteTouchMode
                onToggled: (on) => StreamingPreferences.absoluteTouchMode = !on
            }
        }
    }
}
