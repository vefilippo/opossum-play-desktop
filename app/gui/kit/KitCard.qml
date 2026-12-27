import QtQuick 2.15

// KitRows, one below the other, with a line between those that show
Rectangle {
    id: card

    default property alias rows: column.data

    width: parent ? parent.width : implicitWidth
    implicitWidth: 400
    implicitHeight: column.height + 2 * column.y
    radius: Theme.radiusCard
    color: Theme.surface
    border.color: Theme.border

    Column {
        id: column
        readonly property real controlRoom: width
        x: 22
        y: 5
        width: card.width - 2 * x
    }

    Repeater {
        model: column.children.length

        Rectangle {
            readonly property Item above: column.children[index] || null

            objectName: "divider"
            x: column.x
            y: column.y + (above ? above.y : 0)
            width: column.width
            height: 1
            color: Theme.border
            // Not above the first one, nor for a Repeater
            visible: !!above && above.visible && above.height > 0 && above.y > 0
        }
    }
}
