import QtQuick 2.15
import QtQuick.Templates 2.15 as T

// Sample pieces of the Opossum Play look, for trying fonts and drawing speed.
// Flat fills only, so that Qt's software renderer can draw all of it.
// A FocusScope, so that the focused control survives a StackView handing focus back.
FocusScope {
    id: kit

    property int selectedTile: 0
    property alias switchOn: trialSwitch.checked
    property int choice: 0
    property int presses: 0

    readonly property color bg: "#1D0F1D"
    readonly property color surface: "#2A172A"
    readonly property color surface2: "#3B1F3A"
    readonly property color border: "#55354F"
    readonly property color borderStrong: "#8E7A88"
    readonly property color textColor: "#FBF4E9"
    readonly property color textMuted: "#C4B2BD"
    readonly property color accent: "#F2A33A"
    readonly property color accentText: "#1D0F1D"

    // Arrows move focus here: controllers send them too, and unlike Tab they don't
    // depend on the macOS keyboard navigation setting
    Keys.onLeftPressed: moveFocus(-1, 0)
    Keys.onRightPressed: moveFocus(1, 0)
    Keys.onUpPressed: moveFocus(0, -1)
    Keys.onDownPressed: moveFocus(0, 1)

    // The focusable controls as they appear on screen
    function focusRows() {
        const items = (repeater, from, count) =>
            Array.from({ length: count }, (_, i) => repeater.itemAt(from + i))
        return [
            items(tiles, 0, 3),
            [trialSwitch].concat(items(choices, 0, 3), [amberButton, outlineButton]),
            items(covers, 0, 3),
            items(covers, 3, 3)
        ]
    }

    function moveFocus(dx, dy) {
        const rows = focusRows()
        const r = rows.findIndex(row => row.some(item => item.activeFocus))
        let next = rows[0][0]
        if (r >= 0) {
            const c = rows[r].findIndex(item => item.activeFocus)
            if (dx !== 0) {
                next = rows[r][c + dx]
            } else if (rows[r + dy]) {
                // The control most nearly above or below
                const centre = item => item.mapToItem(content, item.width / 2, 0).x
                const x = centre(rows[r][c])
                next = rows[r + dy].reduce((best, item) =>
                    Math.abs(centre(item) - x) < Math.abs(centre(best) - x) ? item : best)
            } else {
                next = undefined
            }
        }
        // A Tab reason, so that the control shows its focus ring
        if (next)
            next.forceActiveFocus(Qt.TabFocusReason)
    }

    // Scrolls a control focused from the keyboard fully into view, without animation.
    // Controls in the first screenful go back to the very top.
    function reveal(item) {
        if (!item.visualFocus)
            return
        const margin = 8
        const top = item.mapToItem(content, 0, 0).y + content.y - margin
        const bottom = top + item.height + 2 * margin
        page.cancelFlick()
        if (bottom <= page.height)
            page.contentY = 0
        else if (top < page.contentY)
            page.contentY = top
        else if (bottom > page.contentY + page.height)
            page.contentY = Math.min(bottom, page.contentHeight) - page.height
    }

    // Inline components can't rely on this file's ids on Qt 5.15, hence the colour
    // literals in them (accent and text).

    // Drawn inside a control's background, just outside its edge
    component FocusRing: Rectangle {
        objectName: "focusRing"
        anchors.fill: parent
        anchors.margins: -5
        radius: parent.radius + 5
        color: "transparent"
        border.width: 3
        border.color: "#F2A33A"
    }

    component TrialButton: T.Button {
        implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
        implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
    }

    component Label: Text {
        color: "#FBF4E9"
        font.family: "Figtree"
        font.pixelSize: 14
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }

    component Heading: Text {
        color: "#FBF4E9"
        font.family: "Bricolage Grotesque"
        font.letterSpacing: -0.5
    }

    Rectangle {
        anchors.fill: parent
        color: kit.bg
    }

    Flickable {
        id: page
        objectName: "page"
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.height + 48
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        clip: true

        T.ScrollBar.vertical: T.ScrollBar {
            implicitWidth: 10
            padding: 2
            policy: T.ScrollBar.AlwaysOn
            contentItem: Rectangle {
                radius: 3
                color: kit.borderStrong
            }
        }

        Column {
            id: content
            x: 32
            y: 24
            width: page.width - 64
            spacing: 20

            Heading {
                text: "Your consoles · ExtraBold 800"
                font.pixelSize: 28
                font.weight: Font.ExtraBold
            }

            Heading {
                text: "On Living-room PC · SemiBold 600"
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

            Label {
                objectName: "drawingLabel"
                text: GraphicsInfo.api === GraphicsInfo.Software ? "Drawing: software" : "Drawing: GPU"
                color: kit.textMuted
            }

            Grid {
                columns: 2
                columnSpacing: 40
                rowSpacing: 6

                // One row per weight: 14 px on the left, 16 px on the right
                Repeater {
                    model: [
                        { weight: Font.Normal, name: "Regular", size: 14 },
                        { weight: Font.Normal, name: "Regular", size: 16 },
                        { weight: Font.Medium, name: "Medium", size: 14 },
                        { weight: Font.Medium, name: "Medium", size: 16 },
                        { weight: Font.Bold, name: "Bold", size: 14 },
                        { weight: Font.Bold, name: "Bold", size: 16 }
                    ]

                    delegate: Label {
                        text: "Perché no? Già · 0123456789 · " + modelData.size + " px, " + modelData.name
                        font.pixelSize: modelData.size
                        font.weight: modelData.weight
                    }
                }
            }

            Row {
                spacing: 16

                Repeater {
                    id: tiles
                    model: [
                        { name: "Living-room PC", status: "Online · Star Courier is running", online: true },
                        { name: "Game VM", status: "Online", online: true },
                        { name: "Office PC", status: "No signal. I'm playing dead.", online: false }
                    ]

                    delegate: TrialButton {
                        id: tile
                        objectName: "tile" + index
                        width: 280
                        padding: 18
                        onClicked: kit.selectedTile = index
                        onVisualFocusChanged: kit.reveal(tile)

                        contentItem: Column {
                            spacing: 4

                            Heading {
                                text: modelData.name
                                font.pixelSize: 20
                                font.weight: Font.DemiBold
                            }

                            Row {
                                spacing: 8

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 9
                                    height: 9
                                    radius: 4.5
                                    color: modelData.online ? kit.accent : "transparent"
                                    border.width: modelData.online ? 0 : 2
                                    border.color: kit.borderStrong
                                }

                                Label {
                                    text: modelData.status
                                    color: kit.textMuted
                                }
                            }
                        }

                        background: Rectangle {
                            radius: 20
                            color: kit.selectedTile === index || tile.hovered ? kit.surface2 : kit.surface
                            border.color: kit.selectedTile === index ? kit.borderStrong : kit.border

                            FocusRing { visible: tile.visualFocus }
                        }
                    }
                }
            }

            Row {
                spacing: 24

                T.Switch {
                    id: trialSwitch
                    objectName: "switch"
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: 44
                    implicitHeight: 24
                    Keys.onReturnPressed: toggle()
                    Keys.onEnterPressed: toggle()
                    onVisualFocusChanged: kit.reveal(trialSwitch)

                    indicator: Rectangle {
                        width: 44
                        height: 24
                        radius: 12
                        color: trialSwitch.checked ? kit.accent : kit.bg
                        border.color: trialSwitch.checked ? kit.accent : kit.borderStrong

                        Rectangle {
                            x: trialSwitch.checked ? 24 : 4
                            y: 4
                            width: 16
                            height: 16
                            radius: 8
                            color: trialSwitch.checked ? kit.accentText : kit.textMuted
                        }

                        FocusRing { visible: trialSwitch.visualFocus }
                    }
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: segments.width + 12
                    height: segments.height + 12
                    radius: 14
                    color: kit.surface

                    Row {
                        id: segments
                        anchors.centerIn: parent
                        spacing: 6

                        Repeater {
                            id: choices
                            model: ["Full screen", "Borderless", "Window"]

                            delegate: TrialButton {
                                id: segment
                                objectName: "choice" + index
                                horizontalPadding: 13
                                verticalPadding: 7
                                onClicked: kit.choice = index
                                onVisualFocusChanged: kit.reveal(segment)

                                contentItem: Label {
                                    text: modelData
                                    font.weight: Font.Bold
                                    color: kit.choice === index ? kit.accentText : kit.textColor
                                }

                                background: Rectangle {
                                    radius: 9
                                    color: kit.choice === index ? kit.accent
                                           : segment.hovered ? kit.surface2 : "transparent"
                                    FocusRing { visible: segment.visualFocus }
                                }
                            }
                        }
                    }
                }

                TrialButton {
                    id: amberButton
                    objectName: "amberButton"
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalPadding: 18
                    verticalPadding: 10
                    onClicked: kit.presses++
                    onVisualFocusChanged: kit.reveal(amberButton)

                    contentItem: Label {
                        text: "▶ Resume"
                        font.weight: Font.Bold
                        color: kit.accentText
                    }

                    background: Rectangle {
                        radius: height / 2
                        color: amberButton.down ? Qt.darker(kit.accent, 1.2)
                               : amberButton.hovered ? Qt.lighter(kit.accent, 1.1) : kit.accent

                        FocusRing { visible: amberButton.visualFocus }
                    }
                }

                TrialButton {
                    id: outlineButton
                    objectName: "outlineButton"
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalPadding: 18
                    verticalPadding: 10
                    onClicked: kit.presses = 0
                    onVisualFocusChanged: kit.reveal(outlineButton)

                    contentItem: Label {
                        text: "Reset count"
                        font.weight: Font.Bold
                    }

                    background: Rectangle {
                        radius: height / 2
                        color: outlineButton.down ? kit.surface2
                               : outlineButton.hovered ? kit.surface : "transparent"
                        border.color: kit.borderStrong

                        FocusRing { visible: outlineButton.visualFocus }
                    }
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Resume pressed " + kit.presses + " times"
                    color: kit.textMuted
                }
            }

            Grid {
                columns: 3
                spacing: 16

                Repeater {
                    id: covers
                    model: ["Star Courier", "Desktop", "Steam Big Picture",
                            "Hollow Lantern", "Kart Rally Deluxe", "Puzzle Garden"]

                    delegate: TrialButton {
                        id: cover
                        objectName: "cover" + index
                        padding: 0
                        onVisualFocusChanged: kit.reveal(cover)

                        contentItem: Column {
                            spacing: 8

                            Rectangle {
                                width: 210
                                height: 280
                                color: kit.surface

                                Image {
                                    anchors.fill: parent
                                    source: "qrc:/trial/no_app_image.png"
                                    sourceSize: Qt.size(210, 280)
                                    fillMode: Image.PreserveAspectCrop
                                    clip: true
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    color: "transparent"
                                    border.color: kit.border
                                }

                                FocusRing { visible: cover.visualFocus }
                            }

                            Label {
                                text: modelData
                                font.pixelSize: 15
                                font.weight: Font.Bold
                            }
                        }
                    }
                }
            }
        }
    }
}
