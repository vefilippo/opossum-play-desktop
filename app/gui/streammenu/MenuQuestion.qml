import QtQuick 2.15
import "qrc:/gui/kit"

// A question inside the stream menu, in place of its expanded part: what is asked, what follows from it,
// and two buttons, side by side when they fit. The menu gives the words.
Item {
    id: question

    property Item menu: null
    property string title: ""
    property string body: ""
    property string yesText: ""
    property string noText: ""
    property bool danger: false

    readonly property bool besideEachOther: yes.width + 10 + no.width <= width

    objectName: "question"
    height: no.y + no.height

    KitHeading {
        id: heading
        width: parent.width
        text: question.title
        font.pixelSize: 18
        font.letterSpacing: -0.36
    }

    KitText {
        id: bodyText
        y: heading.height + 4
        width: parent.width
        text: question.body
        muted: true
    }

    MenuButton {
        id: yes
        objectName: "question-yes"
        menu: question.menu
        y: bodyText.y + bodyText.height + 16
        primary: true
        danger: question.danger
        text: question.yesText
    }

    MenuButton {
        id: no
        objectName: "question-no"
        menu: question.menu
        x: question.besideEachOther ? yes.width + 10 : 0
        y: question.besideEachOther ? yes.y : yes.y + yes.height + 10
        text: question.noText
    }
}
