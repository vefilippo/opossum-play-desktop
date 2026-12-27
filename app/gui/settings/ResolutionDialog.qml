import QtQuick 2.15

import StreamingPreferences 1.0

import "qrc:/gui/kit"

// Asks for a size of one's own and stores it
KitDialog {
    id: dialog

    readonly property int lowest: StreamingPreferences.minimumDimension
    readonly property int highest: StreamingPreferences.maximumDimension

    function fits(text) {
        const size = Number(text)
        return size >= lowest && size <= highest
    }

    title: qsTr("Custom resolution")
    message: qsTr("With GeForce Experience the PC doesn't change its screen to a size of your own: you set it in the game.")
             + "\n\n" + qsTr("A size that this device or the PC can't handle may stop the stream from working.")
    rejectText: qsTr("Cancel")
    acceptEnabled: fits(widthField.text) && fits(heightField.text)

    onAboutToShow: {
        widthField.text = StreamingPreferences.width
        heightField.text = StreamingPreferences.height
    }
    onOpened: widthField.selectAll()
    onAccepted: StreamingPreferences.setResolution(Number(widthField.text), Number(heightField.text))

    KitRow {
        title: qsTr("Width")
        help: qsTr("From %1 to %2").arg(dialog.lowest).arg(dialog.highest)

        KitField {
            id: widthField
            objectName: "customWidth"
            implicitWidth: 110
            inputMethodHints: Qt.ImhDigitsOnly
            validator: digits
            onAccepted: dialog.accept()
        }
    }

    KitRow {
        title: qsTr("Height")
        help: qsTr("From %1 to %2").arg(dialog.lowest).arg(dialog.highest)

        KitField {
            id: heightField
            objectName: "customHeight"
            implicitWidth: 110
            inputMethodHints: Qt.ImhDigitsOnly
            validator: digits
            onAccepted: dialog.accept()
        }
    }

    // Not an IntValidator: that one lets some languages type separators
    RegularExpressionValidator {
        id: digits
        regularExpression: /[0-9]{0,4}/
    }
}
