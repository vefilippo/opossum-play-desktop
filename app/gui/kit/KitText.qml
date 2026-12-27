import QtQuick 2.15

Text {
    // Explanations, a little smaller
    property bool muted: false

    color: muted ? Theme.textMuted : Theme.text
    font.family: Theme.bodyFont
    font.pixelSize: muted ? 14 : 15
    textFormat: Text.PlainText
    wrapMode: Text.Wrap
}
