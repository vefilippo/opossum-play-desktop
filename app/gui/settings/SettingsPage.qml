import QtQuick 2.15
import QtQuick.Templates 2.15 as T

import SdlGamepadKeyNavigation 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

// The Settings screen: a header, a sidebar with the groups, and the open group. Each group is a file
// of its own, for example PictureGroup.qml. Goes in a StackView, or inside another item.
FocusScope {
    id: page

    // The open one: a "name" from the list below
    property string group: "picture"
    // The PC that is selected on the home page, or null: { uuid, name, index, online, paired, model }
    property var selectedPc: null
    // Settings should close
    signal back()

    readonly property var groups: [
        { name: "picture", title: qsTr("Picture"), file: "PictureGroup.qml" },
        { name: "sound", title: qsTr("Sound and microphone"), file: "SoundGroup.qml" },
        { name: "input", title: qsTr("Mouse and keyboard"), file: "InputGroup.qml" },
        { name: "controller", title: qsTr("Controller"), file: "ControllerGroup.qml" },
        { name: "sharing", title: qsTr("Consoles and sharing"), file: "SharingGroup.qml" },
        { name: "app", title: qsTr("App"), file: "AppGroup.qml" },
        { name: "advanced", title: qsTr("Advanced"), file: "AdvancedGroup.qml" }
    ]
    // An unknown name opens the first one
    readonly property int groupIndex: Math.max(0, groups.findIndex(entry => entry.name === group))

    // From when the page is shown until it is left
    property bool active: false
    // It was active at some time
    property bool shown: false

    function enter() {
        active = true
        shown = true
        // A controller then sends arrows and Return
        SdlGamepadKeyNavigation.setUiNavMode(false)
        updatePreview()
        // Those who use a controller see where they are from the start
        if (SdlGamepadKeyNavigation.getConnectedGamepads() > 0)
            focusSidebar()
    }

    function leave() {
        if (!shown)
            return
        // A stream may be about to open the microphone and to read the preferences. Only once: when this
        // page is destroyed, a newer one may have its preview on.
        if (active) {
            active = false
            updatePreview()
        }
        StreamingPreferences.save()
    }

    function updatePreview() {
        StreamingPreferences.setMicrophoneMonitorActive(active && group === "sound")
    }

    function focusSidebar() {
        sidebar.focusItem(entries.itemAt(groupIndex))
    }

    objectName: "settingsPage"

    onGroupChanged: {
        if (!active)
            return
        StreamingPreferences.save()
        updatePreview()
    }

    T.StackView.onActivated: enter()
    T.StackView.onDeactivating: leave()
    Component.onCompleted: {
        // Without a StackView the page must sit inside another item: without a parent it doesn't count as
        // shown. For a StackView it can be made with createObject(), before it is pushed: "view" is still
        // null then.
        if (parent && !T.StackView.view && !(parent instanceof T.StackView))
            enter()
    }
    // Closing the app doesn't deactivate the page. And after it was left, a field that lost the focus
    // may have written its preference.
    Component.onDestruction: leave()

    // Not again while the key is held: it may have closed a dialog a moment ago
    Keys.onEscapePressed: (event) => {
        if (!event.isAutoRepeat)
            page.back()
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    Item {
        id: header
        width: parent.width
        height: 69

        KitButton {
            id: backButton
            objectName: "back"
            x: 24
            y: 14
            width: 40
            leftPadding: 0
            verticalPadding: 0
            text: "\u2039"
            Accessible.name: qsTr("Back")
            onClicked: page.back()

            contentItem: KitText {
                anchors.fill: parent
                text: backButton.text
                font.pixelSize: 20
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        KitHeading {
            id: title
            anchors.left: backButton.right
            anchors.leftMargin: 14
            anchors.verticalCenter: backButton.verticalCenter
            level: 1
            text: qsTr("Settings")
        }

        KitText {
            id: where
            anchors.left: title.right
            anchors.leftMargin: 14
            anchors.verticalCenter: backButton.verticalCenter
            muted: true
            text: qsTr("on this device")
        }

        KitText {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: backButton.verticalCenter
            width: Math.min(Math.ceil(implicitWidth), parent.width - where.x - where.width - 14 - 24)
            horizontalAlignment: Text.AlignRight
            muted: true
            text: qsTr("Changes save by themselves")
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.border
        }
    }

    KitFocusArea {
        id: sidebar
        objectName: "sidebar"
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        width: 229
        flickable: sidebarScroller
        focus: true

        Flickable {
            id: sidebarScroller
            objectName: "sidebarScroller"
            anchors.fill: parent
            contentHeight: Math.max(height, entriesColumn.y + entriesColumn.height + 18 + version.height + 18)
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: KitScrollBar {}

            Column {
                id: entriesColumn
                x: 14
                y: 18
                width: parent.width - 2 * x
                spacing: 2

                Repeater {
                    id: entries
                    // A number: a change of language then keeps the entries, and the focus with them
                    model: page.groups.length

                    KitNavItem {
                        readonly property var entry: page.groups[index]

                        function goIn(event) {
                            if (event.isAutoRepeat)
                                return
                            page.group = entry.name
                            content.focusFirst()
                        }

                        objectName: "nav-" + entry.name
                        text: entry.title
                        current: page.groupIndex === index
                        onClicked: page.group = entry.name
                        Keys.onReturnPressed: (event) => goIn(event)
                        Keys.onEnterPressed: (event) => goIn(event)
                        Keys.onRightPressed: (event) => goIn(event)
                    }
                }
            }

            KitText {
                id: version
                objectName: "version"
                x: entriesColumn.x + 15
                y: parent.height - height - 18
                width: parent.width - 2 * x
                muted: true
                text: qsTr("Version %1").arg(SystemProperties.versionString)
            }
        }
    }

    Rectangle {
        id: line
        anchors.left: sidebar.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.border
    }

    // Around the area and not on it: only a Left with no control to go to comes here
    Item {
        anchors.left: line.right
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        Keys.onLeftPressed: page.focusSidebar()

        KitFocusArea {
            id: content
            anchors.fill: parent
            flickable: scroller

            Flickable {
                id: scroller
                objectName: "scroller"
                anchors.fill: parent
                contentHeight: loader.y + loader.height + 22
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                T.ScrollBar.vertical: KitScrollBar {}

                Loader {
                    id: loader

                    function open() {
                        scroller.cancelFlick()
                        scroller.contentY = 0
                        // Unlike "source", this gives the group its page from the start
                        setSource(page.groups[page.groupIndex].file, { page: page })
                    }

                    objectName: "group"
                    x: 28
                    y: 22
                    width: scroller.width - 2 * x
                    Component.onCompleted: open()

                    Connections {
                        target: page
                        function onGroupChanged() { loader.open() }
                    }
                }
            }
        }
    }
}
