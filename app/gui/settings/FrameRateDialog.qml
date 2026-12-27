import QtQuick 2.15

import StreamingPreferences 1.0

import "qrc:/gui/kit"

// Asks for a frame rate of one's own, with up to two decimals, and stores it
KitDialog {
    id: dialog

    readonly property int lowest: StreamingPreferences.minimumCustomHz
    readonly property int highest: StreamingPreferences.maximumCustomHz
    // Not a number while there is only a separator
    readonly property real hz: Number(field.text.replace(",", "."))

    // With the decimal comma or point of the language; the field takes both
    function written(rate) {
        const text = String(Number(rate.toFixed(2)))
        return Qt.locale().decimalPoint === "," ? text.replace(".", ",") : text
    }

    title: qsTr("Custom frame rate")
    rejectText: qsTr("Cancel")
    acceptEnabled: hz >= lowest && hz <= highest

    onAboutToShow: {
        const saved = StreamingPreferences.enableFractionalRefreshRate ? StreamingPreferences.customRefreshRate
                                                                       : StreamingPreferences.fps
        field.text = written(saved)
    }
    onOpened: field.selectAll()
    onAccepted: StreamingPreferences.setCustomFrameRate(hz)

    KitRow {
        objectName: "customHzRow"
        title: qsTr("Frames per second")
        help: qsTr("From %1 to %2.").arg(dialog.lowest).arg(dialog.highest) + "\n"
              + qsTr("Decimals, like %1, need Apollo on the PC.").arg(dialog.written(59.94))

        KitField {
            id: field
            objectName: "customHz"
            implicitWidth: 110
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            // Not a DoubleValidator: that one takes only the separator of the computer's language
            validator: RegularExpressionValidator { regularExpression: /[0-9]{0,3}([.,][0-9]{0,2})?/ }
            onAccepted: dialog.accept()
        }
    }
}
