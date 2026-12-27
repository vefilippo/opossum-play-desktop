import QtQuick 2.15
import QtQuick.Templates 2.15 as T

import StreamingPreferences 1.0

// Stands in for SpeedTestDialog.qml, which needs a network and main.qml: the same properties, the
// same id of main.qml, and it closes the same way. The key U is its "Use 42 Mbps". Not shipped.
T.Dialog {
    property var computerModel
    property int computerIndex: -1
    property string pcName: ""

    // What Start would measure now
    readonly property string target: pcName + " " + computerIndex

    objectName: "speedTestDialog"
    width: 300
    height: 200
    modal: true
    onOpened: window.log += "open " + pcName + " " + computerIndex + " " + !!computerModel + " "
    onAboutToHide: stackView.forceActiveFocus()
    Component.onDestruction: window.log += "gone "

    contentItem: Item {
        readonly property string text: target
        objectName: "speedTestContent"
        focus: true
        Keys.onPressed: (event) => {
            if (event.key !== Qt.Key_U)
                return
            StreamingPreferences.autoAdjustBitrate = false
            StreamingPreferences.bitrateKbps = 42000
            close()
        }
    }
}
