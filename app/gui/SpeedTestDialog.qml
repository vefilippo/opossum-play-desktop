import QtQuick 2.15

import SpeedTest 1.0
import StreamingPreferences 1.0

import "qrc:/gui/kit"

// Measures how much of a stream gets from the PC to this device (Apollo's built-in speed test).
KitDialog {
    id: dialog

    property var computerModel
    property int computerIndex: -1
    property string pcName: ""

    property int recommendedKbps: 0
    // What is measured now
    property string step: ""
    // How the test ended: "finished", "failed" or "cancelled", "" before
    property string outcome: ""
    // The same in words
    property string summary: ""

    function formatMbps(kbps) {
        return (kbps / 1000).toLocaleString(Qt.locale(), 'f', kbps % 1000 === 0 ? 0 : 1)
    }

    function clearResults() {
        results.clear()
        recommendedKbps = 0
        step = ""
        outcome = ""
        summary = ""
    }

    function end(how, words) {
        outcome = how
        summary = words
    }

    objectName: "speedTestDialog"
    title: qsTr("Speed test: %1").arg(pcName)
    message: qsTr("Measures how much of a stream gets from %1 to this device, at 5 to 80 Mbps. It takes up to 25 seconds. Don't run it while streaming.").arg(pcName)
    acceptText: ""
    rejectText: qsTr("Close")
    initialFocus: testButton

    onAboutToShow: clearResults()
    onClosed: speedTest.cancel()

    SpeedTest {
        id: speedTest

        onStepStarted: function(bitrateKbps) {
            dialog.step = qsTr("Testing %1 Mbps…").arg(dialog.formatMbps(bitrateKbps))
        }
        onStepFinished: function(bitrateKbps, receivedKbps, lossPercent, jitterMs) {
            results.append({
                "line": qsTr("%1 Mbps → %2 Mbps received, %3% lost, %4 ms jitter")
                            .arg(dialog.formatMbps(bitrateKbps))
                            .arg(dialog.formatMbps(Math.round(receivedKbps)))
                            .arg(lossPercent.toLocaleString(Qt.locale(), 'f', 1))
                            .arg(jitterMs.toLocaleString(Qt.locale(), 'f', 1)),
                "lossy": lossPercent > 1.0
            })
        }
        onFinished: function(rttMs, recommendedKbps) {
            dialog.recommendedKbps = recommendedKbps
            if (recommendedKbps > 0) {
                dialog.end("finished", qsTr("Round trip: %1 ms · Recommended bitrate: %2 Mbps")
                                           .arg(rttMs).arg(dialog.formatMbps(recommendedKbps)))
                // Also while another program is active: nothing has the active focus then
                if (testButton.focus) {
                    tooEarly.restart()
                    useButton.takeFocus(testButton.focusReason)
                }
            } else {
                dialog.end("finished", qsTr("Round trip: %1 ms · This connection loses too much even at 5 Mbps: streaming will stutter.")
                                           .arg(rttMs))
            }
        }
        onFailed: function(message) {
            dialog.end("failed", message)
        }
    }

    // The focus has just moved from "Cancel" to "Use": a press may still be meant for "Cancel"
    Timer {
        id: tooEarly
        objectName: "tooEarly"
        interval: 400
    }

    ListModel {
        id: results
    }

    Column {
        id: lines
        width: parent.width
        spacing: 6
        visible: results.count > 0

        Repeater {
            model: results

            KitText {
                width: lines.width
                muted: true
                // The colour alone would not say it
                text: model.lossy ? model.line + " · " + qsTr("too much lost") : model.line
                color: model.lossy ? Theme.danger : Theme.textMuted
            }
        }
    }

    Row {
        spacing: 12
        visible: speedTest.running

        KitBusy {
            anchors.verticalCenter: parent.verticalCenter
            running: speedTest.running
        }

        KitText {
            muted: true
            text: dialog.step
        }
    }

    KitText {
        width: parent.width
        visible: text !== ""
        text: dialog.summary
        color: dialog.outcome === "failed" ? Theme.danger : dialog.outcome === "cancelled" ? Theme.textMuted : Theme.text
    }

    // Side by side, or one below the other when the texts are long
    Flow {
        width: parent.width
        spacing: 12

        // One button for both, so that the focus stays on it when a test starts or is cancelled
        KitButton {
            id: testButton
            text: speedTest.running ? qsTr("Cancel") : dialog.outcome !== "" ? qsTr("Test again") : qsTr("Start")
            onClicked: {
                if (speedTest.running) {
                    speedTest.cancel()
                    dialog.end("cancelled", qsTr("Cancelled."))
                } else {
                    dialog.clearResults()
                    speedTest.start(dialog.computerModel, dialog.computerIndex)
                }
            }
        }

        KitButton {
            id: useButton
            visible: dialog.recommendedKbps > 0
            primary: true
            text: qsTr("Use %1 Mbps").arg(dialog.formatMbps(dialog.recommendedKbps))
            onClicked: {
                if (tooEarly.running)
                    return
                // Like setting the bitrate by hand in Settings: stop adjusting it automatically.
                StreamingPreferences.autoAdjustBitrate = false
                StreamingPreferences.bitrateKbps = dialog.recommendedKbps
                StreamingPreferences.save()
                dialog.close()
            }
        }
    }
}
