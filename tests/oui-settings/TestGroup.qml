import QtQuick 2.15

import StreamingPreferences 1.0

import "qrc:/gui/kit"
import "qrc:/gui/settings"

// A group with known rows, for the tests of the frame: more than fit in the window. Not shipped.
SettingsGroup {
    KitCard {
        KitRow {
            title: "Choice"

            KitChoice {
                options: [{ label: "a", value: 1 }, { label: "b", value: 2 }]
                value: 1
            }
        }

        KitRow {
            title: "Slider"

            KitSlider {
                objectName: "slider"
                value: 0.5
                onMoved: window.log += "moved "
            }
        }

        KitRow {
            title: "Field"

            // Any preference that is a text
            KitField {
                objectName: "field"
                onEditingFinished: StreamingPreferences.microphoneDevice = text
            }
        }

        KitRow {
            title: "Select"

            KitSelect {
                objectName: "select"
                options: [{ label: "c", value: 1 }, { label: "d", value: 2 }]
                value: 1
            }
        }

        Repeater {
            model: 12

            KitRow {
                title: "Switch"

                KitSwitch { objectName: "switch" + index }
            }
        }
    }
}
