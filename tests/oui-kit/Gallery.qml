import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "qrc:/gui/kit"

// Every control of the kit in every state, laid out like the Settings mockup.
// For the tests and for looking at; not shipped.
Rectangle {
    id: gallery

    property int group: 0
    property int fps: 60
    property string resolution: "1920x1080"
    property bool vsync: true
    property int bitrate: 20000
    property string language: "it"
    property alias page: page
    // More words in the texts, as in Italian and longer languages
    property string more: ""

    width: 1160
    height: 860
    color: Theme.bg

    KitFocusArea {
        id: sidebar
        objectName: "sidebar"
        width: 230
        height: parent.height

        Column {
            x: 14
            y: 18
            width: parent.width - 28
            spacing: 2

            Repeater {
                model: ["Picture", "Sound and microphone", "Mouse and keyboard", "Controller",
                        "Consoles and sharing", "App", "Advanced"]

                KitNavItem {
                    objectName: "nav" + index
                    text: modelData + gallery.more
                    current: gallery.group === index
                    enabled: index !== 6
                    onClicked: gallery.group = index
                }
            }
        }
    }

    Rectangle {
        x: 230
        width: 1
        height: parent.height
        color: Theme.border
    }

    // Gets the Left that leads nowhere in the page
    Item {
        x: 231
        width: parent.width - x
        height: parent.height
        Keys.onLeftPressed: sidebar.focusFirst()

        KitFocusArea {
            anchors.fill: parent
            flickable: page

            Flickable {
                id: page
                objectName: "page"
                anchors.fill: parent
                contentHeight: content.height + 44
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                T.ScrollBar.vertical: KitScrollBar {}

                Column {
                    id: content
                    x: 28
                    y: 22
                    width: page.width - 56
                    spacing: 14

                    Column {
                        width: parent.width
                        spacing: 4

                        KitHeading { width: parent.width; level: 1; text: "Settings" }
                        KitHeading { width: parent.width; text: "Picture" + gallery.more }
                        KitText { width: parent.width; muted: true; text: "Higher numbers look sharper but need a faster connection." + gallery.more }
                    }

                    KitCard {
                        KitRow {
                            title: "Resolution" + gallery.more
                            help: "Native matches the screen you're on." + gallery.more

                            KitChoice {
                                objectName: "resolution"
                                options: [
                                    { label: "Native", value: "1920x1200" }, { label: "720p", value: "1280x720" },
                                    { label: "1080p", value: "1920x1080" }, { label: "1440p", value: "2560x1440" },
                                    { label: "4K", value: "3840x2160" }, { label: "Custom", value: "custom" }
                                ]
                                value: gallery.resolution
                                onChosen: (value) => gallery.resolution = value
                            }
                        }

                        KitRow {
                            title: "Frames per second" + gallery.more
                            help: "60 is smooth for most games." + gallery.more

                            KitChoice {
                                objectName: "fps"
                                options: [
                                    { label: "30", value: 30 }, { label: "60", value: 60 },
                                    { label: "Screen's" + gallery.more, value: 144 }, { label: "Custom", value: 0 }
                                ]
                                value: gallery.fps
                                onChosen: (value) => gallery.fps = value
                            }
                        }

                        KitRow {
                            title: "Bitrate" + gallery.more
                            help: "Lower it if the picture stutters." + gallery.more

                            KitSlider {
                                objectName: "bitrate"
                                from: 500
                                to: 80000
                                step: 500
                                value: gallery.bitrate
                                onMoved: (value) => gallery.bitrate = value
                            }

                            KitSelect {
                                objectName: "mbps"
                                options: [{ label: "20 Mbps", value: 20000 }, { label: "40 Mbps", value: 40000 }]
                                value: 20000
                            }

                            KitButton { objectName: "test"; text: "Test connection" + gallery.more }
                        }

                        KitRow {
                            title: "HDR" + gallery.more
                            help: "Only on HDR screens, with a game that supports it." + gallery.more

                            KitSwitch { objectName: "hdr" }
                        }

                        KitRow {
                            title: "V-Sync" + gallery.more
                            help: "Off lowers the delay, but the picture can tear." + gallery.more

                            KitSwitch {
                                objectName: "vsync"
                                checked: gallery.vsync
                                onToggled: (on) => gallery.vsync = on
                            }
                        }
                    }

                    KitCard {
                        KitRow {
                            title: "Too wide, so it sits below" + gallery.more
                            help: "The options wrap when even the whole row is too narrow." + gallery.more

                            KitChoice {
                                objectName: "wide"
                                options: ["Automatic", "Hardware decoding", "Software decoding", "Whatever works best",
                                          "Direct3D 11", "Direct3D 12", "Vulkan", "Nothing at all"]
                                    .map(name => ({ label: name + gallery.more, value: name }))
                                value: "Vulkan"
                            }
                        }

                        KitRow {
                            title: "Disabled, off and on" + gallery.more
                            help: "This computer can't show HDR." + gallery.more

                            KitSwitch { enabled: false }
                            KitSwitch { enabled: false; checked: true }
                        }

                        KitRow {
                            enabled: false
                            title: "Disabled" + gallery.more

                            KitChoice {
                                options: [{ label: "30", value: 30 }, { label: "60", value: 60 }]
                                value: 60
                            }
                            KitSlider { value: 0.4 }
                            KitSelect { options: [{ label: "Automatic", value: 0 }]; value: 0 }
                            KitButton { text: "Export…" }
                        }
                    }

                    KitCard {
                        KitRow {
                            title: "Buttons" + gallery.more

                            KitButton { objectName: "plain"; text: "Import…" }
                            KitButton { objectName: "primary"; text: "Save"; primary: true }
                            KitButton { objectName: "danger"; text: "Remove"; danger: true }
                            KitButton { objectName: "dangerPrimary"; text: "Remove PC"; danger: true; primary: true }
                            KitButton { text: "Save"; primary: true; enabled: false }
                        }

                        KitRow {
                            title: "Level" + gallery.more
                            help: "I can hear you." + gallery.more

                            KitMeter { level: 0.55; active: true }
                            KitMeter { level: 0.55 }
                        }

                        KitRow {
                            title: "Menu and busy sign" + gallery.more
                            help: "The menu also opens with a right click, a long press and the Menu key." + gallery.more

                            KitBusy { running: true }
                            KitButton {
                                id: more
                                objectName: "more"
                                text: "\u2026"
                                hasMenu: true
                                onClicked: menu.openAt(more)
                                onMenuRequested: (x, y) => menu.openAtPoint(more, x, y)
                            }
                        }

                        KitRow {
                            title: "Fields" + gallery.more

                            KitField { objectName: "field"; implicitWidth: 150; text: "1920" }
                            KitField { implicitWidth: 150; placeholder: "PC name" }
                            KitField { implicitWidth: 150; password: true; text: "opossum1" }
                            KitField { implicitWidth: 150; text: "Off"; enabled: false }
                        }

                        KitRow {
                            title: "Language" + gallery.more

                            KitSelect {
                                objectName: "language"
                                options: ["Automatic", "Deutsch", "English", "Français", "简体中文", "Norwegian Bokmål",
                                          "русский", "Español", "日本語", "Tiếng Việt", "ภาษาไทย", "Esperanto", "it",
                                          "Українська", "Ελληνικά", "עברית", "繁體中文", "Português", "Português do Brasil",
                                          "Türkçe", "Polski", "Čeština"].map(name => ({ label: name === "it" ? "Italiano" : name, value: name }))
                                value: gallery.language
                                onChosen: (value) => gallery.language = value
                            }
                        }
                    }
                }
            }
        }
    }

    KitMenu {
        id: menu
        entries: [
            { text: "Show all games" + gallery.more, value: "showAll" },
            { text: "Pair with a one-time password" + gallery.more, value: "otp" },
            { text: "Wake" + gallery.more, value: "wake", enabled: false },
            { text: "Start automatically" + gallery.more, value: "direct", checked: true },
            { text: "Hide" + gallery.more, value: "hide", checked: false },
            { text: "Remove" + gallery.more, value: "delete", danger: true }
        ]
    }

    KitDialog {
        objectName: "busyDialog"
        title: "Pair with Living-room PC" + gallery.more
        message: "Enter 1234 on the PC. This closes by itself when the PC answers." + gallery.more
        busy: true
        acceptText: ""
        rejectText: "Cancel"
    }

    KitDialog {
        objectName: "customDialog"
        title: "Custom resolution" + gallery.more
        message: "The picture is stretched when its shape differs from your screen's." + gallery.more
        acceptText: "Use this" + gallery.more
        rejectText: "Cancel"

        KitRow {
            title: "Width"
            KitField { implicitWidth: 120; text: "1600" }
        }
        KitRow {
            title: "Height"
            KitField { implicitWidth: 120; text: "900" }
        }
    }

    KitDialog {
        objectName: "dangerDialog"
        title: "Remove Living-room PC?" + gallery.more
        message: "You can add it again later. You'll have to pair it again." + gallery.more
        acceptText: "Remove"
        rejectText: "Keep it"
        danger: true
    }
}
