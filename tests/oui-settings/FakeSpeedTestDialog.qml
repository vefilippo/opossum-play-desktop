import QtQuick 2.15

import StreamingPreferences 1.0

import "qrc:/gui/kit"

// Stands in for SpeedTestDialog.qml, whose test needs a network: the same properties, and like that one
// a KitDialog, which gives the focus back itself. The key U is its "Use 42 Mbps". Not shipped.
KitDialog {
    property var computerModel
    property int computerIndex: -1
    property string pcName: ""

    // What Start would measure now
    readonly property string target: pcName + " " + computerIndex

    objectName: "speedTestDialog"
    title: pcName
    acceptText: ""
    rejectText: "Close"
    initialFocus: stage
    onOpened: window.log += "open " + pcName + " " + computerIndex + " " + !!computerModel + " "
    Component.onDestruction: window.log += "gone "

    Item {
        id: stage
        readonly property string text: target
        objectName: "speedTestContent"
        width: 200
        height: 40
        activeFocusOnTab: true
        Keys.onPressed: (event) => {
            if (event.key !== Qt.Key_U)
                return
            StreamingPreferences.autoAdjustBitrate = false
            StreamingPreferences.bitrateKbps = 42000
            close()
        }
    }
}
