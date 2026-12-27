import QtQuick 2.15
import QtQuick.Templates 2.15 as T

// For a Flickable or ListView: T.ScrollBar.vertical: KitScrollBar {}
// Shows whenever there is something to scroll.
T.ScrollBar {
    id: bar

    implicitWidth: 10
    padding: 2
    visible: size < 1

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 30
        radius: 3
        color: bar.pressed ? Theme.textMuted : Theme.borderStrong
    }
}
