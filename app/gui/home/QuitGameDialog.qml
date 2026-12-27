import QtQuick 2.15
import "qrc:/gui/kit"

// Asks before the running game is quit, alone or to play another one. Games are named by app id, and
// what runs is looked at again when the user has answered: it can have changed meanwhile.
KitDialog {
    id: dialog

    property var appModel: null

    signal start(int appId, string name, bool resume)
    // nextAppId is 0 when nothing is to be played afterwards
    signal quit(string name, int nextAppId, string nextName)

    // The game the question is about. A game that isn't in the PC's list has no name.
    property int oldAppId: 0
    property string oldName: ""
    property int nextAppId: 0
    property string nextName: ""

    function ask(appId, name) {
        if (appModel.runningAppId === 0)
            return
        oldAppId = appModel.runningAppId
        oldName = appModel.runningAppName
        nextAppId = appId
        nextName = name
        open()
    }

    danger: true
    title: oldName !== "" ? qsTr("Quit %1?").arg(oldName) : qsTr("Quit the running game?")
    message: qsTr("Unsaved progress is lost.")
    acceptText: nextAppId !== 0 ? qsTr("Quit and play %1").arg(nextName) : qsTr("Quit game")
    rejectText: qsTr("Cancel")

    onAccepted: {
        const running = appModel.runningAppId
        if (running === oldAppId)
            quit(oldName, nextAppId, nextName)
        else if (nextAppId !== 0 && (running === 0 || running === nextAppId))
            start(nextAppId, nextName, running === nextAppId)
        else if (running !== 0)
            ask(nextAppId, nextName) // the yes wasn't for this one
    }
}
