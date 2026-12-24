import QtQuick
import "."

/**
 * What the two talk buttons (KanteTalkButton, KanteTalkRound) share, without a look: the states'
 * words, what a press means in each state, and the ways to press it (mouse, Space, Enter, a
 * screen reader). The states themselves are KanteTalkButton's enums, as the apps name them.
 */
Item {
    id: talk

    property int talkState: KanteTalkButton.State.Ready
    property int mode: KanteTalkButton.Mode.Hold
    /** Input level 0..1 while listening. */
    property real level: 0
    /** Words per state (an app sets its translations). */
    property var titles: [qsTr("Speak"), qsTr("Listening"), qsTr("Thinking"), qsTr("Speaking"), qsTr("No microphone")]
    property var hints: [qsTr("Hold Space"), qsTr("Release to send"), "", qsTr("Tap to interrupt"), qsTr("Open settings")]
    /** The second line while ready in Toggle mode: the key that presses. */
    property string spaceHint: qsTr("Space")
    /** Overrides the second line of the current state (e.g. "1,2 s" while thinking). */
    property string hint: ""

    signal talkStarted()
    signal talkEnded()
    signal interruptRequested()
    signal errorActionRequested()

    readonly property bool listening: talkState === KanteTalkButton.State.Listening
    readonly property string title: titles[talkState] || ""
    readonly property string hintText: hint.length > 0 ? hint
        : (talkState === KanteTalkButton.State.Ready && mode === KanteTalkButton.Mode.Toggle ? spaceHint : (hints[talkState] || ""))

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.onPressAction: talk.click()

    function press() {
        if (talkState === KanteTalkButton.State.Ready) {
            talkStarted()
        } else if (talkState === KanteTalkButton.State.Listening && mode === KanteTalkButton.Mode.Toggle) {
            talkEnded()
        } else if (talkState === KanteTalkButton.State.Speaking) {
            interruptRequested()
        } else if (talkState === KanteTalkButton.State.Error) {
            errorActionRequested()
        }
    }
    function release() {
        if (listening && mode === KanteTalkButton.Mode.Hold) talkEnded()
    }
    /** One activation without holding (Enter, a screen reader's press): toggles in both modes. */
    function click() {
        if (listening) talkEnded()
        else press()
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space && !event.isAutoRepeat) { talk.press(); event.accepted = true }
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { talk.click(); event.accepted = true }
    }
    Keys.onReleased: event => {
        if (event.key === Qt.Key_Space && !event.isAutoRepeat) { talk.release(); event.accepted = true }
    }

    /** The mark of Thinking (a diamond) or Error (a triangle) as an SVG path, `s` its size. */
    function markPath(s) {
        return talkState === KanteTalkButton.State.Thinking
            ? "M " + s / 2 + " 0 L " + s + " " + s / 2 + " L " + s / 2 + " " + s + " L 0 " + s / 2 + " Z"
            : "M " + s / 2 + " 0 L " + s + " " + s + " L 0 " + s + " Z"
    }

    TapHandler {
        onPressedChanged: {
            if (pressed) {
                talk.forceActiveFocus(Qt.MouseFocusReason)
                talk.press()
            } else {
                talk.release()
            }
        }
    }
    HoverHandler { cursorShape: talk.talkState === KanteTalkButton.State.Thinking ? Qt.ArrowCursor : Qt.PointingHandCursor }
}
