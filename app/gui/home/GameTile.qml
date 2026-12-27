import QtQuick 2.15
import QtQuick.Window 2.15
import "qrc:/gui/kit"

// One game of GameGrid: its cover with the name below. All that can be seen is made only while the tile
// is near the view, because a PC can have hundreds of games.
//
// A MouseArea only to know whether the mouse is over the tile, with what is on it: it takes no presses.
MouseArea {
    id: tile

    property int appId: 0
    property string name: ""
    property bool running: false
    property bool isHidden: false
    property bool isAutomatic: false
    // Of these, a picture is always a cover
    property bool isAppCollectorGame: false
    property url picture
    property bool near: false

    property int coverWidth: 0
    property int coverHeight: 0
    property int nameHeight: 0
    // The size covers are read at, in the screen's pixels
    property size pictureSize

    readonly property alias control: control

    signal chosen()
    // At this point of the tile's control
    signal menuRequested(Item control, real x, real y)
    // The control got the focus of its KitFocusArea, or lost it, or got it for another reason
    signal focusNoted(Item control)

    readonly property int coverRadius: 14
    readonly property int dotsSize: 34

    function takeFocus(reason) {
        control.takeFocus(reason)
    }

    acceptedButtons: Qt.NoButton
    hoverEnabled: true

    KitPressable {
        id: control

        objectName: "tile" + tile.appId
        width: tile.coverWidth
        height: tile.height
        text: tile.name
        accessibleDescription: [tile.running ? qsTr("Resume") : "", tile.isHidden ? qsTr("Hidden") : ""]
                               .filter(part => part !== "").join(", ")
        onFocusChanged: tile.focusNoted(control)
        onFocusReasonChanged: tile.focusNoted(control)
        hasMenu: true
        onClicked: tile.chosen()
        onMenuRequested: (x, y) => tile.menuRequested(control, x, y)

        background: Loader {
            anchors.fill: parent
            active: tile.near
            sourceComponent: face
        }
    }

    // Beside the control and not in it, so that it can be pressed. Arrows skip it: keyboards and
    // controllers have the menu key.
    Loader {
        x: tile.coverWidth - tile.dotsSize - 8
        y: 8
        active: tile.near && tile.containsMouse
        sourceComponent: dots
    }

    Component {
        id: face

        Item {
            Rectangle {
                id: cover

                readonly property bool hasPicture: !!pictureLoader.item && pictureLoader.item.isCover

                objectName: "face"
                width: tile.coverWidth
                height: tile.coverHeight
                radius: tile.coverRadius
                color: Theme.surface2

                KitText {
                    objectName: "nameOnCover"
                    anchors.fill: parent
                    anchors.margins: 14
                    anchors.bottomMargin: tile.running ? 62 : 14
                    visible: !cover.hasPicture
                    text: tile.name
                    color: tile.isHidden ? Theme.textMuted : Theme.text
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }

                Loader {
                    id: pictureLoader
                    anchors.fill: parent
                    // The app's own placeholder isn't worth reading
                    active: tile.pictureSize.width > 0 && String(tile.picture) !== "" && String(tile.picture) !== "qrc:/res/no_app_image.png"
                    sourceComponent: coverPicture
                }

                Rectangle {
                    anchors.fill: parent
                    radius: tile.coverRadius
                    color: "transparent"
                    border.width: tile.running ? 3 : 1
                    border.color: tile.running ? Theme.accent : tile.containsMouse ? Theme.borderStrong : Theme.border
                }

                Loader {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    active: tile.running
                    sourceComponent: resume
                }

                FocusRing { visible: control.visualFocus }
            }

            KitText {
                y: tile.coverHeight + 8
                width: parent.width
                height: tile.nameHeight
                text: tile.name
                color: tile.isHidden ? Theme.textMuted : Theme.text
                font.weight: Font.Bold
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }

    Component {
        id: coverPicture

        Item {
            id: art

            objectName: "picture"
            readonly property url file: tile.picture
            // Of the file, once it is known and if it matters
            property size fileSize: Qt.size(0, 0)
            // 3:4, give or take what rounding does: no placeholder has that shape
            readonly property bool isUsualShape: Math.abs(image.implicitWidth * 4 - image.implicitHeight * 3) <= 4
            readonly property bool isPlaceholder: (fileSize.width === 130 && fileSize.height === 180)     // GFE 2.0
                                                  || (fileSize.width === 628 && fileSize.height === 888)  // GFE 3.0
            readonly property bool isCover: image.status === Image.Ready
                                            && (tile.isAppCollectorGame || isUsualShape || (fileSize.width > 0 && !isPlaceholder))

            onFileChanged: fileSize = Qt.size(0, 0)

            Image {
                id: image
                objectName: "cover"
                anchors.fill: parent
                visible: art.isCover
                opacity: tile.isHidden ? 0.4 : 1
                source: art.file
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize: tile.pictureSize
            }

            // The size of the file is lost when it is read at the tile's size. This goes as soon as it has
            // told it: a picture at its full size takes much memory.
            Loader {
                active: image.status === Image.Ready && !art.isUsualShape && !tile.isAppCollectorGame && art.fileSize.width <= 0
                sourceComponent: Image {
                    objectName: "trueSize"
                    visible: false
                    source: art.file
                    asynchronous: true
                    cache: false
                    onStatusChanged: {
                        if (status === Image.Ready)
                            art.fileSize = Qt.size(implicitWidth, implicitHeight)
                    }
                }
            }

            // Rounds the corners: a mask would need a graphics card. It fits in the space between tiles.
            Rectangle {
                anchors.fill: parent
                anchors.margins: -border.width
                visible: art.isCover
                radius: tile.coverRadius + border.width
                color: "transparent"
                border.width: 7
                border.color: Theme.bg
            }
        }
    }

    // Only a sign: pressing anywhere on the tile resumes
    Component {
        id: resume

        Rectangle {
            objectName: "resume"
            width: Math.min(words.x + words.implicitWidth + 17, tile.coverWidth - 16)
            height: 36
            radius: height / 2
            color: Theme.accent

            // A triangle: the right half of a square on its corner, made wider. As a letter it can come
            // out as an emoji.
            Item {
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                width: 11
                height: 12
                clip: true

                Item {
                    height: parent.height
                    transform: Scale { xScale: 11 / 6 }

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.height / Math.SQRT2
                        height: width
                        rotation: 45
                        antialiasing: true
                        color: Theme.onAccent
                    }
                }
            }

            KitText {
                id: words
                x: 32
                width: parent.width - x - 12
                height: parent.height
                text: qsTr("Resume")
                color: Theme.onAccent
                font.pixelSize: 14
                font.weight: Font.Bold
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
        }
    }

    Component {
        id: dots

        KitPressable {
            id: button

            objectName: "dots"
            width: tile.dotsSize
            height: tile.dotsSize
            text: qsTr("Menu")
            activeFocusOnTab: false
            onClicked: {
                // Where it is when the menu closes
                control.takeFocus(Qt.MouseFocusReason)
                tile.menuRequested(control, parent.x, parent.y + height + 6)
            }

            background: Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: button.hovered ? Theme.surface2 : Theme.bg
                border.color: Theme.borderStrong

                Row {
                    anchors.centerIn: parent
                    spacing: 3

                    Repeater {
                        model: 3

                        Rectangle {
                            width: 4
                            height: 4
                            radius: 2
                            color: Theme.text
                        }
                    }
                }
            }
        }
    }
}
