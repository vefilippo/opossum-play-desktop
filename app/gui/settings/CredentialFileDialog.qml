import QtQuick 2.15
import Qt.labs.platform 1.1 as Platform

// The system's own dialog for a credential file. In a file of its own because some Linux packages have
// no Qt.labs.platform, and so that tests can replace it: they need saving, file, visible,
// parentWindow, open(), accepted() and rejected().
Platform.FileDialog {
    // Whether to choose where to save, or a file that exists
    property bool saving: true

    fileMode: saving ? Platform.FileDialog.SaveFile : Platform.FileDialog.OpenFile
    nameFilters: [qsTr("Credential file (*.pheme-cred)")]
    defaultSuffix: "pheme-cred"
}
