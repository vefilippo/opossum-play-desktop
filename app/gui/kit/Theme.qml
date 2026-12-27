pragma Singleton
import QtQuick 2.15

// The Opossum Play look. Colour codes live here and nowhere else.
QtObject {
    id: theme

    readonly property color bg: "#1D0F1D"
    readonly property color surface: "#2A172A"
    readonly property color surface2: "#3B1F3A"
    readonly property color border: "#55354F"
    readonly property color borderStrong: "#8E7A88"
    readonly property color text: "#FBF4E9"
    readonly property color textMuted: "#C4B2BD"
    readonly property color accent: "#F2A33A"
    // What is written on the accent is the background's plum. An alias, because QML
    // takes "onAccent:" followed by a value for a signal handler.
    readonly property alias onAccent: theme.bg
    readonly property color danger: "#FF8F4D"

    readonly property int radiusCard: 20
    readonly property int radiusControl: 12
    readonly property int focusWidth: 3
    readonly property int motion: 180

    readonly property string headingFont: "Bricolage Grotesque"
    readonly property string bodyFont: "Figtree"
}
