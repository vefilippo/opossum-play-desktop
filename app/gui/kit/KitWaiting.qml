import QtQuick 2.15

// A whole page that waits for something: fills its parent. Texts that are empty take no room.
Rectangle {
    id: waiting

    property string title: ""
    property string detail: ""
    // To be typed somewhere else, such as a PIN
    property string code: ""
    property string hint: ""
    property string warning: ""
    // The dots above the title. Their place stays when they are gone.
    property bool running: true

    readonly property int margin: 24
    readonly property real room: Math.max(0, Math.min(640, width - 2 * margin))

    anchors.fill: parent
    color: Theme.bg

    // In the middle, or higher when what is at the bottom needs the room
    Column {
        x: Math.round((waiting.width - width) / 2)
        y: Math.max(waiting.margin, Math.min(Math.round((waiting.height - height) / 2), foot.y - waiting.margin - height))
        width: waiting.room
        spacing: 12

        Item {
            width: parent.width
            // Further from the title than the texts are from each other
            height: busy.implicitHeight + 8

            KitBusy {
                id: busy
                x: Math.round((parent.width - width) / 2)
                running: waiting.running
            }
        }

        KitHeading {
            width: parent.width
            visible: text !== ""
            level: 1
            text: waiting.title
            horizontalAlignment: Text.AlignHCenter
        }

        KitText {
            width: parent.width
            visible: text !== ""
            muted: true
            text: waiting.detail
            horizontalAlignment: Text.AlignHCenter
        }

        // Figures of one width: Qt 5 can't ask the font for them
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: waiting.code !== ""
            Accessible.role: Accessible.StaticText
            // Read one by one
            Accessible.name: waiting.code.split("").join(" ")

            Repeater {
                model: waiting.code.split("")

                KitText {
                    width: 44
                    text: modelData
                    font.pixelSize: 52
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.ignored: true
                }
            }
        }
    }

    Column {
        id: foot
        x: Math.round((waiting.width - width) / 2)
        y: waiting.height - 40 - height
        width: waiting.room
        spacing: 20

        KitCard {
            objectName: "warning"
            visible: waiting.warning !== ""

            KitText {
                width: parent.width
                topPadding: 12
                bottomPadding: 12
                text: waiting.warning
            }
        }

        KitText {
            width: parent.width
            visible: text !== ""
            muted: true
            text: waiting.hint
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
