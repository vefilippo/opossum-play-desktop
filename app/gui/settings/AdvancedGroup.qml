import QtQuick 2.15

import StreamingPreferences 1.0

import "qrc:/gui/kit"

SettingsGroup {
    title: qsTr("Advanced")
    subtitle: qsTr("Change these only if something goes wrong.")

    KitCard {
        KitRow {
            objectName: "videoDecoderSelectionRow"
            title: qsTr("Video decoder")

            KitChoice {
                objectName: "videoDecoderSelection"
                options: [
                    { label: qsTr("Automatic"), value: StreamingPreferences.VDS_AUTO },
                    { label: qsTr("Hardware"), value: StreamingPreferences.VDS_FORCE_HARDWARE },
                    { label: qsTr("Software"), value: StreamingPreferences.VDS_FORCE_SOFTWARE }
                ]
                value: StreamingPreferences.videoDecoderSelection
                onChosen: (value) => StreamingPreferences.videoDecoderSelection = value
            }
        }

        KitRow {
            objectName: "videoCodecConfigRow"
            title: qsTr("Video codec")

            KitChoice {
                objectName: "videoCodecConfig"
                options: [
                    { label: qsTr("Automatic"), value: StreamingPreferences.VCC_AUTO },
                    { label: qsTr("H.264"), value: StreamingPreferences.VCC_FORCE_H264 },
                    { label: qsTr("HEVC"), value: StreamingPreferences.VCC_FORCE_HEVC },
                    { label: qsTr("AV1"), value: StreamingPreferences.VCC_FORCE_AV1 }
                ]
                value: StreamingPreferences.videoCodecConfig
                onChosen: (value) => StreamingPreferences.videoCodecConfig = value
            }
        }

        KitRow {
            objectName: "rendererBackendRow"
            title: qsTr("Renderer")

            KitSelect {
                objectName: "rendererBackend"
                options: [
                    { label: qsTr("Automatic"), value: StreamingPreferences.RB_AUTO },
                    { label: qsTr("Vulkan"), value: StreamingPreferences.RB_VULKAN },
                    { label: qsTr("OpenGL"), value: StreamingPreferences.RB_OPENGL }
                ]
                value: StreamingPreferences.rendererBackend
                onChosen: (value) => StreamingPreferences.rendererBackend = value
            }
        }

        KitRow {
            objectName: "enableYUV444Row"
            title: qsTr("Full colour (YUV 4:4:4)")
            help: qsTr("Sharper text. Experimental.")

            KitSwitch {
                objectName: "enableYUV444"
                checked: StreamingPreferences.enableYUV444
                // The recommended bitrate follows
                onToggled: (on) => StreamingPreferences.setYuv444(on)
            }
        }

        KitRow {
            objectName: "unlockBitrateRow"
            title: qsTr("Allow very high bitrates")
            help: qsTr("Experimental. With this off, the bitrate is limited to %1 Mbps.").arg(StreamingPreferences.bitrateLimitKbps / 1000)

            KitSwitch {
                objectName: "unlockBitrate"
                checked: StreamingPreferences.unlockBitrate
                onToggled: (on) => StreamingPreferences.setUnlockBitrate(on)
            }
        }
    }
}
