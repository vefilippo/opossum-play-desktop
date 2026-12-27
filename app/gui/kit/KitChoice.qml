import QtQuick 2.15
import "KitFocus.js" as Focus

// A few options side by side, wrapping when they don't fit. Each takes the focus; only a press chooses.
// Outside a KitRow, KitCard or KitDialog, set the width yourself.
Rectangle {
    id: choice

    // [{ label, value }]; a value can be anything and is compared with ===
    property var options: []
    property var value
    signal chosen(var value)

    readonly property Item row: Focus.rowOf(choice)
    readonly property int padding: 4

    implicitWidth: Focus.widthInARow(flow.children, 0) + 2 * padding
    implicitHeight: flow.height + 2 * padding
    width: Math.min(implicitWidth, Focus.room(choice))
    radius: Theme.radiusControl
    color: Theme.bg

    Accessible.role: Accessible.Grouping
    Accessible.name: row ? row.title : ""
    Accessible.description: row ? row.help : ""

    Flow {
        id: flow
        x: choice.padding
        y: choice.padding
        width: choice.width - 2 * choice.padding

        Repeater {
            // A number, so that a change in the options keeps the items, and the focus with them
            model: choice.options ? choice.options.length : 0

            KitPressable {
                id: option

                readonly property var entry: choice.options[index]
                readonly property bool chosen: !!entry && entry.value === choice.value

                text: entry ? entry.label : ""
                width: Math.min(implicitWidth, flow.width)
                leftPadding: 13
                verticalPadding: 8
                accessibleRole: Accessible.RadioButton
                Accessible.checkable: true
                Accessible.checked: chosen
                // The words of the row are the group's, not each option's
                accessibleDescription: ""
                onClicked: choice.chosen(entry.value)

                contentItem: KitText {
                    anchors.fill: parent
                    text: option.text
                    color: option.chosen ? Theme.onAccent : Theme.text
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    anchors.fill: parent
                    radius: 9
                    color: option.chosen ? Theme.accent : option.hovered || option.down ? Theme.surface2 : "transparent"

                    FocusRing { visible: option.visualFocus }
                }
            }
        }
    }
}
