import QtQuick 2.15

import StreamingPreferences 1.0
import SystemProperties 1.0

import "qrc:/gui/kit"

SettingsGroup {
    id: group

    // A chosen language that only a restart can show
    property bool restartNeeded: false

    // Each language with its name in that language. The others have translations too unfinished to
    // offer, and are listed only for someone who has one stored.
    readonly property var languages: [
        { label: qsTr("Automatic"), value: StreamingPreferences.LANG_AUTO },
        { label: "Deutsch", value: StreamingPreferences.LANG_DE },
        { label: "English", value: StreamingPreferences.LANG_EN },
        { label: "Français", value: StreamingPreferences.LANG_FR },
        { label: "简体中文", value: StreamingPreferences.LANG_ZH_CN },
        { label: "Norwegian Bokmål", value: StreamingPreferences.LANG_NB_NO },
        { label: "русский", value: StreamingPreferences.LANG_RU },
        { label: "Español", value: StreamingPreferences.LANG_ES },
        { label: "日本語", value: StreamingPreferences.LANG_JA },
        { label: "Tiếng Việt", value: StreamingPreferences.LANG_VI },
        { label: "ภาษาไทย", value: StreamingPreferences.LANG_TH },
        { label: "한국어", value: StreamingPreferences.LANG_KO },
        { label: "Magyar", value: StreamingPreferences.LANG_HU },
        { label: "Nederlands", value: StreamingPreferences.LANG_NL },
        { label: "Svenska", value: StreamingPreferences.LANG_SV },
        { label: "Türkçe", value: StreamingPreferences.LANG_TR },
        { label: "繁體中文", value: StreamingPreferences.LANG_ZH_TW },
        { label: "Português", value: StreamingPreferences.LANG_PT },
        { label: "Ελληνικά", value: StreamingPreferences.LANG_EL },
        { label: "Italiano", value: StreamingPreferences.LANG_IT },
        { label: "Język polski", value: StreamingPreferences.LANG_PL },
        { label: "Čeština", value: StreamingPreferences.LANG_CS },
        { label: "Български", value: StreamingPreferences.LANG_BG },
        { label: "தமிழ்", value: StreamingPreferences.LANG_TA }
    ]
    readonly property var hiddenLanguages: [
        { label: "Українська", value: StreamingPreferences.LANG_UK },
        { label: "Português do Brasil", value: StreamingPreferences.LANG_PT_BR },
        { label: "हिन्दी, हिंदी", value: StreamingPreferences.LANG_HI },
        { label: "עִבְרִית", value: StreamingPreferences.LANG_HE },
        { label: "کرمانجیی خواروو", value: StreamingPreferences.LANG_CKB },
        { label: "Lietuvių kalba", value: StreamingPreferences.LANG_LT },
        { label: "Eesti", value: StreamingPreferences.LANG_ET },
        { label: "Esperanto", value: StreamingPreferences.LANG_EO }
    ]

    function chooseLanguage(language) {
        // Retranslating is expensive
        if (language === StreamingPreferences.language)
            return
        StreamingPreferences.language = language
        restartNeeded = !StreamingPreferences.retranslate()
    }

    title: qsTr("App")

    KitCard {
        KitRow {
            objectName: "languageRow"
            title: qsTr("Language")
            help: group.restartNeeded ? qsTr("Restart Opossum Play to see the new language.") : ""

            KitSelect {
                objectName: "language"
                options: group.languages.concat(group.hiddenLanguages.filter(
                             entry => entry.value === StreamingPreferences.language))
                value: StreamingPreferences.language
                onChosen: (value) => group.chooseLanguage(value)
            }
        }

        KitRow {
            objectName: "uiDisplayModeRow"
            visible: SystemProperties.hasDesktopEnvironment
            title: qsTr("Open the app")

            KitChoice {
                objectName: "uiDisplayMode"
                options: [
                    { label: qsTr("In a window"), value: StreamingPreferences.UI_WINDOWED },
                    { label: qsTr("Maximised"), value: StreamingPreferences.UI_MAXIMIZED },
                    { label: qsTr("Full screen"), value: StreamingPreferences.UI_FULLSCREEN }
                ]
                value: StreamingPreferences.uiDisplayMode
                onChosen: (value) => StreamingPreferences.uiDisplayMode = value
            }
        }

        KitRow {
            objectName: "keepAwakeRow"
            title: qsTr("Keep the screen awake while playing")

            KitSwitch {
                objectName: "keepAwake"
                checked: StreamingPreferences.keepAwake
                onToggled: (on) => StreamingPreferences.keepAwake = on
            }
        }

        KitRow {
            objectName: "richPresenceRow"
            visible: SystemProperties.hasDiscordIntegration
            title: qsTr("Show the game on Discord")

            KitSwitch {
                objectName: "richPresence"
                checked: StreamingPreferences.richPresence
                onToggled: (on) => StreamingPreferences.richPresence = on
            }
        }
    }

    KitCard {
        KitRow {
            objectName: "connectionWarningsRow"
            title: qsTr("Warn me when the connection is poor")

            KitSwitch {
                objectName: "connectionWarnings"
                checked: StreamingPreferences.connectionWarnings
                onToggled: (on) => StreamingPreferences.connectionWarnings = on
            }
        }

        KitRow {
            objectName: "configurationWarningsRow"
            title: qsTr("Warn me about settings that may not work")

            KitSwitch {
                objectName: "configurationWarnings"
                checked: StreamingPreferences.configurationWarnings
                onToggled: (on) => StreamingPreferences.configurationWarnings = on
            }
        }

        KitRow {
            objectName: "showPerformanceOverlayRow"
            title: qsTr("Show stats while playing")
            help: qsTr("Turn them on or off during a game with Ctrl+%1+Shift+S or Select+L1+R1+X.").arg(altKey)

            KitSwitch {
                objectName: "showPerformanceOverlay"
                checked: StreamingPreferences.showPerformanceOverlay
                onToggled: (on) => StreamingPreferences.showPerformanceOverlay = on
            }
        }
    }
}
