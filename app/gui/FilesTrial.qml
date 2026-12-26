import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import Qt.labs.platform 1.1 as Platform

Rectangle {
    color: "#2d2d2d"
    focus: true
    property string status: "Drop files here, type, scroll, open both dialogs"

    Keys.onEscapePressed: filesTrial.close()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Label { text: status; color: "white"; Layout.fillWidth: true; elide: Text.ElideMiddle }
        TextField {
            Layout.fillWidth: true
            placeholderText: "Type here. Nothing should reach the game"
            onTextChanged: filesTrial.note("typed length " + text.length)
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: 500
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                width: list.width
                text: "file " + index + ".txt"
                onClicked: { status = "Clicked file " + index; filesTrial.note("clicked row") }
            }
        }
        RowLayout {
            Button { text: "Pick files…"; onClicked: { filesTrial.note("open dialog"); openDialog.open() } }
            Button { text: "Save as…"; onClicked: { filesTrial.note("save dialog"); saveDialog.open() } }
            CheckBox { text: "Show hidden" }
            Item { Layout.fillWidth: true }
            Button { text: "Close"; onClicked: filesTrial.close() }
        }
        ProgressBar { Layout.fillWidth: true; from: 0; to: 100; value: filesTrial.percent }
        Label { text: filesTrial.percent + "%"; color: "white" }
    }

    DropArea {
        anchors.fill: parent
        onDropped: {
            status = drop.urls.length + " file(s) dropped"
            filesTrial.note("dropped " + drop.urls.length)
            drop.accept(Qt.CopyAction)
        }
    }

    Platform.FileDialog {
        id: openDialog
        fileMode: Platform.FileDialog.OpenFiles
        onAccepted: { status = files.length + " file(s) picked"; filesTrial.note("picked " + files.length) }
        onRejected: filesTrial.note("open dialog cancelled")
    }
    // Only the name is asked for: the trial writes nothing
    Platform.FileDialog {
        id: saveDialog
        fileMode: Platform.FileDialog.SaveFile
        onAccepted: { status = "Save name chosen"; filesTrial.note("save name chosen") }
        onRejected: filesTrial.note("save dialog cancelled")
    }
}
