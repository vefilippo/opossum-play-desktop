import QtQuick 2.15

Text {
    // 1 for the screen's name, 2 for what is in it
    property int level: 2

    color: Theme.text
    font.family: Theme.headingFont
    font.pixelSize: level === 1 ? 26 : 22
    font.weight: level === 1 ? Font.ExtraBold : Font.DemiBold
    font.letterSpacing: level === 1 ? -0.52 : -0.44
    textFormat: Text.PlainText
    wrapMode: Text.Wrap
    Accessible.role: Accessible.Heading
    Accessible.name: text
}
