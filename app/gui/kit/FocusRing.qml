import QtQuick 2.15

// The amber outline of the focused control. Goes inside the shape it surrounds.
Rectangle {
    // Between the shape and the ring; negative draws the ring inside the shape
    property int gap: 2

    objectName: "focusRing"
    anchors.fill: parent
    anchors.margins: -(gap + border.width)
    radius: parent.radius + gap + border.width
    color: "transparent"
    border.width: Theme.focusWidth
    border.color: Theme.accent
}
