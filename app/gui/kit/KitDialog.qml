import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Window 2.15
import "KitFocus.js" as Focus

// A question or a small form over the whole window: open() shows it. Escape rejects; a press
// outside does nothing, so that what was typed isn't lost.
// The app must have no Shortcut for Escape with Qt.ApplicationShortcut: it would come before the dialog.
// Not a T.Dialog: Qt 6 lets that one say "accepted" before it closes, and Qt 5 after. Here the focus is
// always back at the opener first, so that whoever listens can open another dialog.
T.Popup {
    id: dialog

    property string title: ""
    property string message: ""
    // Without a text there is no such button
    property string acceptText: qsTr("OK")
    property string rejectText: ""
    // Something is going on that the message tells about
    property bool busy: false
    property bool acceptEnabled: true
    // For what can't be undone: starts on the reject button
    property bool danger: false
    // What gets the focus first, if it can. Else the first field, or a button.
    property Item initialFocus: null
    // The page under the dialog, for one that opens while the page still has to choose what has the focus.
    // It gets the focus back, and with it whatever it chose. Else what had the focus gets it.
    property Item page: null
    default property alias content: body.data

    signal accepted()
    signal rejected()

    readonly property Item overlay: T.Overlay.overlay
    readonly property int margin: 24
    readonly property Item windowFocus: overlay ? overlay.Window.activeFocusItem : null
    // What had the focus before
    property var memory: null

    function accept() {
        if (!visible || !acceptEnabled)
            return
        close()
        accepted()
    }

    function reject() {
        if (!visible)
            return
        close()
        rejected()
    }

    function firstField(root) {
        return Focus.controls(root).find(item => item instanceof KitField)
    }

    function firstToFocus() {
        if (initialFocus && initialFocus.visible && initialFocus.enabled)
            return initialFocus
        const buttons = danger ? [rejectButton, acceptButton] : [acceptButton, rejectButton]
        return firstField(body) || buttons.find(button => button.visible && button.enabled) || area
    }

    // Keys always have a place: when the focused control goes, for example the accept button while
    // something is going on, the focus moves to the reject button. It stays there when the control comes
    // back: whoever is about to press Return must not press something else.
    function keepFocus() {
        // Not from a list that is open, and not while another program is active: nothing has the focus then
        if (!opened || !Focus.contains(area, area.windowFocus))
            return
        const usable = Focus.controls(area)
        if (usable.some(item => item.activeFocus))
            return
        // Else it has the focus again as soon as it is back
        if (area.lastFocused)
            area.lastFocused.focus = false
        Focus.give(usable.includes(rejectButton) ? rejectButton : firstToFocus(), Qt.TabFocusReason)
    }

    // For a dialog that opens while another program is active
    onWindowFocusChanged: {
        if (windowFocus)
            Focus.note(windowFocus)
    }

    parent: overlay
    // Not anchors.centerIn, which can end on half a pixel
    x: overlay ? Math.round((overlay.width - width) / 2) : 0
    y: overlay ? Math.round((overlay.height - height) / 2) : 0
    width: overlay ? Math.min(480, overlay.width - 2 * margin) : 480
    height: Math.min(Math.ceil(area.implicitHeight), overlay ? overlay.height - 2 * margin : Infinity)
    padding: 0
    modal: true
    focus: true
    // Escape is handled below: this one needs the window to be active
    closePolicy: T.Popup.NoAutoClose

    onAboutToShow: {
        // Not when it was in another dialog
        memory = page && Focus.contains(page, windowFocus) ? { around: Focus.surroundings(page), reason: Qt.TabFocusReason }
                                                           : Focus.remember(windowFocus, overlay)
        scroller.contentY = 0
        // The item Qt puts around the contents is the dialog for screen readers
        area.parent.Accessible.role = Accessible.Dialog
        area.parent.Accessible.name = Qt.binding(() => dialog.title)
    }

    onOpened: {
        Focus.give(firstToFocus(), Qt.TabFocusReason)
    }

    onClosed: {
        const before = memory
        memory = null
        Focus.restore(before)
    }

    T.Overlay.modal: Rectangle {
        color: Qt.rgba(Theme.bg.r, Theme.bg.g, Theme.bg.b, 0.75)
    }

    background: Rectangle {
        radius: Theme.radiusCard
        color: Theme.surface
        border.color: Theme.borderStrong
    }

    contentItem: KitFocusArea {
        id: area

        flickable: scroller
        // Hiding a control doesn't always take the focus from it, so that is watched too
        readonly property bool isThere: !!lastFocused && lastFocused.visible && lastFocused.enabled
        // Later, when everything that changes together has changed
        onWindowFocusChanged: Qt.callLater(dialog.keepFocus)
        onIsThereChanged: if (!isThere) Qt.callLater(dialog.keepFocus)
        implicitHeight: scroller.y + scroller.contentHeight + buttons.height + dialog.margin

        Keys.onEscapePressed: function(event) {
            // Not when the key is still down from closing a list
            if (!event.isAutoRepeat)
                dialog.reject()
        }

        Flickable {
            id: scroller
            // Clear of the round corners when scrolled
            y: 1
            width: parent.width
            height: parent.height - y - buttons.height - dialog.margin
            contentHeight: texts.height + 2 * dialog.margin
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            T.ScrollBar.vertical: KitScrollBar {}

            Column {
                id: texts
                x: dialog.margin
                y: dialog.margin
                width: scroller.width - 2 * dialog.margin
                spacing: 12

                KitHeading {
                    width: parent.width
                    text: dialog.title
                }

                Item {
                    width: parent.width
                    height: Math.max(message.text !== "" ? message.height : 0, dialog.busy ? firstLine.height : 0)
                    visible: message.text !== "" || dialog.busy

                    // As high as one line of the message
                    Item {
                        id: firstLine
                        width: sign.implicitWidth
                        height: Math.ceil(metrics.height)

                        FontMetrics {
                            id: metrics
                            font: message.font
                        }

                        KitBusy {
                            id: sign
                            anchors.verticalCenter: parent.verticalCenter
                            running: dialog.busy
                        }
                    }

                    KitText {
                        id: message
                        x: dialog.busy ? firstLine.width + 12 : 0
                        width: parent.width - x
                        visible: text !== ""
                        text: dialog.message
                        color: Theme.textMuted
                    }
                }

                Column {
                    id: body
                    readonly property real controlRoom: width
                    width: parent.width
                    spacing: 12
                }
            }
        }

        // Side by side, or one below the other when the texts are long
        Grid {
            id: buttons

            readonly property real room: area.width - 2 * dialog.margin

            anchors.right: parent.right
            anchors.rightMargin: dialog.margin
            anchors.bottom: parent.bottom
            anchors.bottomMargin: dialog.margin
            // One button alone gets one column: an empty second one would still take its spacing
            columns: dialog.rejectText !== "" && dialog.acceptText !== "" && Focus.widthInARow(children, spacing) <= room ? 2 : 1
            spacing: 12
            horizontalItemAlignment: Grid.AlignRight

            KitButton {
                id: rejectButton
                width: Math.min(implicitWidth, buttons.room)
                visible: text !== ""
                text: dialog.rejectText
                onClicked: dialog.reject()
            }

            KitButton {
                id: acceptButton
                width: Math.min(implicitWidth, buttons.room)
                visible: text !== ""
                text: dialog.acceptText
                primary: true
                danger: dialog.danger
                enabled: dialog.acceptEnabled
                onClicked: dialog.accept()
            }
        }
    }
}
