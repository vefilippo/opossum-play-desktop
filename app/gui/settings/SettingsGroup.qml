import QtQuick 2.15

import "qrc:/gui/kit"

// What every group starts with: its heading, and then the KitCards written in its file
Column {
    id: group

    // The SettingsPage
    property var page: null
    property string title: ""
    property string subtitle: ""
    // What the key is called in the shortcuts of this group
    property bool isMac: Qt.platform.os === "osx"
    readonly property string altKey: isMac ? "Option" : "Alt"

    spacing: 14

    Column {
        width: parent.width
        spacing: 4

        KitHeading {
            width: parent.width
            text: group.title
        }

        KitText {
            width: parent.width
            visible: text !== ""
            muted: true
            text: group.subtitle
        }
    }
}
