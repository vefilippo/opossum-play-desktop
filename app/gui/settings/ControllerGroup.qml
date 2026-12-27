import QtQuick 2.15

import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

SettingsGroup {
    title: qsTr("Controller")

    KitCard {
        KitRow {
            objectName: "swapFaceButtonsRow"
            title: qsTr("Swap A/B and X/Y")
            help: qsTr("For Nintendo-style controllers.")

            KitSwitch {
                objectName: "swapFaceButtons"
                checked: StreamingPreferences.swapFaceButtons
                onToggled: (on) => StreamingPreferences.swapFaceButtons = on
            }
        }

        KitRow {
            objectName: "gamepadMouseRow"
            title: qsTr("Hold Start to move the mouse")

            KitSwitch {
                objectName: "gamepadMouse"
                checked: StreamingPreferences.gamepadMouse
                onToggled: (on) => StreamingPreferences.gamepadMouse = on
            }
        }

        KitRow {
            objectName: "backgroundGamepadRow"
            visible: SystemProperties.hasDesktopEnvironment
            title: qsTr("Keep working when another window is in front")

            KitSwitch {
                objectName: "backgroundGamepad"
                checked: StreamingPreferences.backgroundGamepad
                onToggled: (on) => StreamingPreferences.backgroundGamepad = on
            }
        }

        KitRow {
            objectName: "multiControllerRow"
            title: qsTr("Always show one controller to the PC")
            help: qsTr("For games that need one before they start.")

            KitSwitch {
                objectName: "multiController"
                checked: !StreamingPreferences.multiController
                onToggled: (on) => StreamingPreferences.multiController = !on
            }
        }
    }
}
