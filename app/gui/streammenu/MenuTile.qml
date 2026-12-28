import QtQuick 2.15
import "qrc:/gui/kit"

// A tile of the stream menu's row (filled), or an entry of its expanded part (not filled): a title and,
// under it, the state or why it can't act. Its ring follows the menu's "current"; choosing it is up to
// the menu. The menu sets the width; the height follows the words.
Item {
    id: tile

    property Item menu: null
    property string title: ""
    property string detail: ""
    property bool canAct: true
    // What StreamMenuState.actionChosen says when it is chosen, if the menu doesn't handle it itself
    property string action: ""
    property bool filled: true
    // A small triangle after the title: 1 points up, -1 down, 0 none
    property int arrow: 0

    readonly property bool isMenuItem: true
    readonly property bool isCurrent: menu !== null && menu.current === objectName
    readonly property int sidePadding: filled ? 14 : 8
    readonly property int endPadding: filled ? 12 : 5
    readonly property int arrowRoom: arrow !== 0 ? 16 : 0

    implicitWidth: Math.ceil(Math.max(titleText.implicitWidth + arrowRoom, detailText.implicitWidth)) + 2 * sidePadding
    implicitHeight: Math.max(filled ? 67 : 30, Math.ceil(detailText.visible ? detailText.y + detailText.height : titleText.y + titleText.height) + endPadding)
    height: implicitHeight

    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: detail
    Accessible.onPressAction: menu.choose(tile)

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusControl
        color: tile.filled ? (mouse.containsMouse ? Qt.lighter(Theme.surface2, 1.2) : Theme.surface2)
                           : (mouse.containsMouse ? Theme.surface2 : "transparent")

        FocusRing { visible: tile.isCurrent }
    }

    KitText {
        id: titleText
        x: tile.sidePadding
        y: tile.endPadding
        width: tile.width - 2 * tile.sidePadding - tile.arrowRoom
        text: tile.title
        color: tile.canAct ? Theme.text : Theme.textMuted
        font.weight: Font.Bold
    }

    // A square turned by 45°, half of it shown
    Item {
        visible: tile.arrow !== 0
        x: titleText.x + Math.min(titleText.contentWidth, titleText.width) + 7
        y: titleText.y + Math.round((titleText.font.pixelSize * 1.35 - height) / 2)
        width: 10
        height: 5
        clip: true

        Rectangle {
            x: 1.5
            y: tile.arrow > 0 ? 1.5 : -3.5
            width: 7
            height: 7
            rotation: 45
            color: Theme.text
        }
    }

    KitText {
        id: detailText
        x: tile.sidePadding
        y: titleText.y + titleText.height + 2
        width: tile.width - 2 * tile.sidePadding
        visible: text !== ""
        text: tile.detail
        muted: true
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onPressed: tile.menu.touch(tile)
        onClicked: tile.menu.choose(tile)
    }
}
