import QtQuick 2.15
import "KitFocus.js" as Focus

// Words on the left and controls on the right, or below the words when there isn't enough room.
// Controls take their name and description for screen readers from here. To make a control wider or
// narrower, set its implicitWidth: the row decides from that.
// A control outside a KitRow, KitCard or KitDialog has no such limit: set its width yourself.
Item {
    id: row

    property string title: ""
    property string help: ""
    default property alias controls: flow.data

    readonly property bool isKitRow: true
    readonly property real controlRoom: width
    readonly property int gap: 20
    readonly property int margin: 14
    readonly property int controlsWidth: Focus.widthInARow(flow.children, flow.spacing)
    // The words may wrap, but not into a narrow column
    readonly property real wordsWidth: Math.min(240, Math.ceil(Math.max(titleText.implicitWidth, helpText.implicitWidth)))
    readonly property bool stacked: controlsWidth > width - gap - wordsWidth

    width: parent ? parent.width : implicitWidth
    implicitWidth: controlsWidth + gap + wordsWidth
    implicitHeight: 2 * margin + (stacked ? words.height + 10 + flow.height : Math.max(words.height, flow.height))

    Column {
        id: words
        y: row.stacked ? row.margin : Math.round((row.height - height) / 2)
        width: row.stacked ? row.width : row.width - row.controlsWidth - row.gap
        spacing: 3

        KitText {
            id: titleText
            width: parent.width
            text: row.title
            font.weight: Font.Bold
        }

        KitText {
            id: helpText
            width: parent.width
            visible: text !== ""
            text: row.help
            muted: true
        }
    }

    Flow {
        id: flow
        x: row.stacked ? 0 : row.width - width
        y: row.stacked ? row.margin + words.height + 10 : Math.round((row.height - height) / 2)
        width: Math.min(row.controlsWidth, row.width)
        spacing: 20
    }
}
