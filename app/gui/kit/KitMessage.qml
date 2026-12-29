import QtQuick 2.15
import SystemProperties 1.0

// Says what happened: open() shows it, and OK or Escape closes it. With a helpUrl it has a Help button.
KitDialog {
    id: dialog

    property alias text: dialog.message
    // The page that explains it, or ""
    property string helpUrl: ""

    // Not one of the dialog's own two buttons, which are what Return and Escape press
    KitButton {
        visible: dialog.helpUrl !== "" && SystemProperties.hasBrowser
        text: qsTr("Help")
        onClicked: {
            dialog.close()
            Qt.openUrlExternally(dialog.helpUrl)
        }
    }
}
