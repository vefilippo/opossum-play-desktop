import QtQuick 2.15

import ComputerModel 1.0
import "qrc:/gui/kit"

// One PC of the ConsoleList, which gives it its place and size. The buttons lie beside what is pressed to
// choose the PC, not in it: the arrow keys find them only like this.
Item {
    id: card

    property string name
    property int cardState: ComputerModel.Checking
    property string runningGame
    property bool wakeable: false
    property bool waking: false
    property bool selected: false

    // As high as this it shows everything
    readonly property int neededHeight: Math.max(80, Math.ceil(words.height) + 2 * words.y)
    readonly property bool online: cardState !== ComputerModel.Checking && cardState !== ComputerModel.Off
    readonly property string stateText: {
        switch (cardState) {
        case ComputerModel.Off: return qsTr("No signal. I'm playing dead.")
        case ComputerModel.Unsupported: return qsTr("The PC's streaming software isn't supported")
        case ComputerModel.NotPaired: return qsTr("Not paired yet. Select it to pair.")
        case ComputerModel.Running: return runningGame ? qsTr("Online · %1 is running").arg(runningGame)
                                                       : qsTr("Online · a game is running")
        case ComputerModel.Online: return qsTr("Online")
        default: return qsTr("Checking…")
        }
    }

    // What takes the focus for the whole card
    readonly property Item main: body
    readonly property bool wakeHasFocus: wake.focus

    signal chosen()
    signal wakeRequested()
    signal removeRequested()
    // Below the button, or at a point of an item
    signal menuRequested(Item item, bool atPoint, real x, real y)

    // The part that has the focus, or gets it when the program or this part of the screen has it again
    function focusedPart() {
        return [body, wake, more].find(part => part.focus) || null
    }

    Keys.onDeletePressed: function(event) {
        if (!event.isAutoRepeat)
            card.removeRequested()
    }

    KitPressable {
        id: body
        objectName: "card"
        anchors.fill: parent
        text: card.name
        accessibleDescription: card.stateText
        Accessible.selectable: true
        Accessible.selected: card.selected
        hasMenu: true
        onClicked: card.chosen()
        onMenuRequested: (x, y) => card.menuRequested(body, true, x, y)

        background: Rectangle {
            objectName: "shape"
            anchors.fill: parent
            radius: Theme.radiusCard
            color: card.selected || body.down ? Theme.surface2 : Theme.surface
            border.width: card.selected ? 3 : 1
            border.color: card.selected ? Theme.accent : body.hovered ? Theme.borderStrong : Theme.border

            FocusRing { visible: body.visualFocus }
        }

        contentItem: Column {
            id: words
            x: 20
            // From the top, so that a card whose text has more lines stays level with the others in its row
            y: 18
            width: (wake.visible ? wake.x - 10 : more.x - 4) - x
            spacing: 3

            // Qt 5 and 6 don't give this font's lines the same height
            Item {
                width: parent.width
                height: 24

                KitText {
                    objectName: "name"
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    text: card.name
                    font.family: Theme.headingFont
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    // Names in Hebrew or Arabic too
                    horizontalAlignment: Text.AlignLeft
                }
            }

            Item {
                width: parent.width
                height: stateLine.height

                Rectangle {
                    objectName: "dot"
                    y: Math.round((metrics.height - height) / 2)
                    width: 9
                    height: 9
                    radius: height / 2
                    color: card.online ? Theme.accent : "transparent"
                    border.width: card.online ? 0 : 2
                    border.color: Theme.borderStrong
                }

                KitText {
                    id: stateLine
                    objectName: "state"
                    x: 16
                    width: parent.width - x
                    muted: true
                    text: card.stateText
                    horizontalAlignment: Text.AlignLeft

                    FontMetrics {
                        id: metrics
                        font: stateLine.font
                    }
                }
            }
        }
    }

    // Under Wake, for while that is disabled: a press, such as the second of a double click, doesn't choose
    // the PC, and the menu opens as anywhere on the card
    KitPressable {
        id: underWake
        z: 1
        anchors.fill: wake
        visible: wake.visible
        activeFocusOnTab: false
        Accessible.ignored: true
        hasMenu: true
        onMenuRequested: (x, y) => {
            body.focusByMouse()
            card.menuRequested(underWake, true, x, y)
        }
    }

    KitButton {
        id: wake
        objectName: "wake"
        // Above the card, also while that has the focus
        z: 2
        x: more.x - width - 2
        anchors.verticalCenter: parent.verticalCenter
        visible: card.cardState === ComputerModel.Off && card.wakeable
        enabled: !card.waking
        text: card.waking ? qsTr("Waking…") : qsTr("Wake")
        accessibleDescription: card.name
        hasMenu: true
        onClicked: card.wakeRequested()
        onMenuRequested: (x, y) => card.menuRequested(wake, true, x, y)
    }

    KitPressable {
        id: more
        objectName: "more"
        z: 2
        x: card.width - width - 11
        y: 11
        width: 34
        // Past the middle of the card, however high that is: the arrow keys then see it on one line with the
        // card and Wake, and Down leads to the next card
        height: Math.max(34, Math.ceil(card.height / 2) + 1 - y)
        text: qsTr("More actions")
        accessibleDescription: card.name
        accessibleRole: Accessible.ButtonMenu
        hasMenu: true
        onClicked: card.menuRequested(more, false, 0, 0)
        onMenuRequested: (x, y, byKeyboard) => card.menuRequested(more, !byKeyboard, x, y)

        background: Item {
            anchors.fill: parent

            Rectangle {
                width: parent.width
                height: width
                radius: width / 2
                color: more.down || more.hovered ? Theme.border : "transparent"

                // Figtree has no such sign
                Row {
                    anchors.centerIn: parent
                    spacing: 3

                    Repeater {
                        model: 3

                        Rectangle {
                            width: 4
                            height: 4
                            radius: 2
                            color: more.hovered ? Theme.text : Theme.textMuted
                        }
                    }
                }

                FocusRing {
                    gap: -Theme.focusWidth
                    visible: more.visualFocus
                }
            }
        }
    }
}
