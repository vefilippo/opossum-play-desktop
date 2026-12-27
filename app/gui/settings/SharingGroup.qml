import QtQuick 2.15

import ClipboardManager 1.0
import ComputerManager 1.0
import StreamingPreferences 1.0

import "qrc:/gui/kit"

SettingsGroup {
    id: group

    // In MB, with the saved one in its place
    readonly property var sizes: {
        const usual = [1, 2, 5, 10, 25, 50, 100]
        const saved = ClipboardManager.maxContentSizeMB
        return usual.includes(saved) ? usual : usual.concat(saved).sort((a, b) => a - b)
    }

    function setFindPcs(on) {
        if (StreamingPreferences.enableMdns === on)
            return
        StreamingPreferences.enableMdns = on
        // The search starts and stops with the polling. "window" is the one of main.qml.
        if (typeof window !== "undefined" && window.pollingActive) {
            ComputerManager.stopPollingAsync()
            ComputerManager.startPolling()
        }
    }

    title: qsTr("Consoles and sharing")
    subtitle: qsTr("Your PCs, the clipboard, and your other devices.")

    KitCard {
        KitRow {
            objectName: "enableMdnsRow"
            title: qsTr("Find PCs on this network")

            KitSwitch {
                objectName: "enableMdns"
                checked: StreamingPreferences.enableMdns
                onToggled: (on) => group.setFindPcs(on)
            }
        }

        KitRow {
            objectName: "gameOptimizationsRow"
            title: qsTr("Adjust game settings for streaming")

            KitSwitch {
                objectName: "gameOptimizations"
                checked: StreamingPreferences.gameOptimizations
                onToggled: (on) => StreamingPreferences.gameOptimizations = on
            }
        }

        KitRow {
            objectName: "quitAppAfterRow"
            title: qsTr("Close the game when I leave")
            help: qsTr("You lose anything you haven't saved.")

            KitSwitch {
                objectName: "quitAppAfter"
                checked: StreamingPreferences.quitAppAfter
                onToggled: (on) => StreamingPreferences.quitAppAfter = on
            }
        }

        KitRow {
            objectName: "detectNetworkBlockingRow"
            title: qsTr("Warn me if the network blocks streaming")

            KitSwitch {
                objectName: "detectNetworkBlocking"
                checked: StreamingPreferences.detectNetworkBlocking
                onToggled: (on) => StreamingPreferences.detectNetworkBlocking = on
            }
        }
    }

    KitCard {
        KitRow {
            objectName: "isEnabledRow"
            title: qsTr("Share the clipboard")
            help: qsTr("Text only. While you play, with PCs running Apollo.")

            KitSwitch {
                objectName: "isEnabled"
                checked: ClipboardManager.isEnabled
                onToggled: (on) => ClipboardManager.isEnabled = on
            }
        }

        KitRow {
            objectName: "maxContentSizeMBRow"
            visible: ClipboardManager.isEnabled
            title: qsTr("Largest size")

            KitSelect {
                objectName: "maxContentSizeMB"
                options: group.sizes.map(size => ({ label: qsTr("%1 MB").arg(size), value: size }))
                value: ClipboardManager.maxContentSizeMB
                onChosen: (value) => ClipboardManager.maxContentSizeMB = value
            }
        }

        KitRow {
            objectName: "showNotificationsRow"
            visible: ClipboardManager.isEnabled
            title: qsTr("Tell me when something is copied")

            KitSwitch {
                objectName: "showNotifications"
                checked: ClipboardManager.showNotifications
                onToggled: (on) => ClipboardManager.showNotifications = on
            }
        }
    }

    KitCard {
        visible: credentialDialogs.available

        KitRow {
            objectName: "credentialFileRow"
            title: qsTr("Set up another device")
            help: qsTr("Save a file that lets it connect without a PIN. Keep the file private.")

            KitButton {
                id: exportButton
                objectName: "exportFile"
                text: qsTr("Export…")
                onClicked: credentialDialogs.exportFile(exportButton)
            }

            KitButton {
                id: importButton
                objectName: "importFile"
                text: qsTr("Import…")
                onClicked: credentialDialogs.importFile(importButton)
            }
        }
    }

    CredentialDialogs {
        id: credentialDialogs
    }
}
