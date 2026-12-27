import QtQuick 2.15

// An entry of a sidebar, as wide as its parent
KitPressable {
    id: item

    property bool current: false

    width: parent ? parent.width : implicitWidth
    leftPadding: 15
    rightPadding: 12
    verticalPadding: 12
    accessibleRole: Accessible.PageTab
    Accessible.selectable: true
    Accessible.selected: current

    contentItem: KitText {
        anchors.fill: parent
        text: item.text
        font.weight: Font.Bold
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        anchors.fill: parent
        radius: Theme.radiusControl
        color: !item.current && (item.hovered || item.down) ? Theme.surface : "transparent"

        // The amber edge follows the round corners: it is a shape that looks out from behind another
        Rectangle {
            visible: item.current
            width: 2 * radius
            height: parent.height
            radius: parent.radius
            color: Theme.accent
        }
        Rectangle {
            visible: item.current
            x: 3
            width: parent.width - x
            height: parent.height
            radius: parent.radius
            color: Theme.surface2
        }

        FocusRing { visible: item.visualFocus }
    }
}
