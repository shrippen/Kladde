import QtQuick
import QtQuick.Controls as QQC2
import "."

/**
 * Steps of a process (a wizard): `model` is a list of labels, `current` the active index.
 * With `KanteStyle.corners` Stepped a step and its frames are stepped, the bar ends between
 * the stairs; the sign stays square, as a check box.
 * Every state has a shape besides its colour (Kante 1.27, WCAG 1.4.1), as `.steps` on the web:
 *
 *   done      green bar, a filled square with a check mark instead of the number
 *   current   thick accent bar, the number on a filled primary square, the step framed
 *             with a 2 px outline, its label in the strong text colour
 *   upcoming  thin bar, the number in a hollow square, muted label
 *   skipped   a passed step in `skipped` (1.49): muted 4 px bar, a dash in a hollow square,
 *             so a step the user left out never shows the done check (Kontra: latency)
 *   error     a step in `errors`, in whatever position: negative bar, an exclamation mark on a
 *             filled negative square, the label in the negative colour; the current step keeps
 *             its outline, in the negative colour
 *
 * `clickable`: a step is a button (click, Return, Enter or Space fire `activated(index)`),
 * reachable by Tab, with a frame under the pointer and focus brackets. Off by default: the steps
 * only show where a process stands.
 *
 * Screen readers hear each step as "Step 2 of 4: Recognise, current"; the words come
 * from `stepText` and `stateNames`, an app sets its translations once.
 *
 * `reached` (default none) lists steps that are done whatever their place, for goals met in any
 * order: such a step looks done and is heard as done (a current one "current, done"), the
 * current step keeps its marks. `celebrate(index, text, author)` pulses one step once (a halo in
 * the positive colour; no pulse with `KanteStyle.animate` off) and shows `text` for `cheerTime`
 * ms in a small card (a popup: over whatever comes later in the page, not cut by a clipping parent,
 * no focus) under the steps, over the author's name when given. The card takes no room: nothing moves. A screen reader hears it once, when it appears.
 *
 * Narrower than all labels need (a width set by a layout, e.g. half a laptop screen): only
 * the current step keeps its label, the others show their sign (Kante 1.39, `compact`).
 *
 *   ┌──────────────┬────┬────┬────┐
 *   │ ■01          │ □02│ □03│ □04│     compact: the current step named, the rest by number
 *   │ INSTRUMENT   │    │    │    │
 *
 * `orientation: Qt.Vertical` for a narrow column: the steps stand one below the other over the
 * full width, the bar at the left edge, the label beside the sign. Every label shows and wraps,
 * so the steps are never compact; only clickable ones are at least 44 px high.
 *
 *   ┃ ■  GRUSS
 *   ┃ 02 NACH DEM WEG FRAGEN UND
 *   ┃    DICH VERABSCHIEDEN
 */
Item {
    id: steps

    property var model: []
    property int current: 0
    /** Qt.Horizontal (default): in a row. Qt.Vertical: one below the other. */
    property int orientation: Qt.Horizontal
    /** Words of a step for screen readers; %1 its number, %2 the count. */
    property string stepText: qsTr("Step %1 of %2")
    property var stateNames: ({ done: qsTr("done"), current: qsTr("current"), upcoming: qsTr("upcoming"), skipped: qsTr("skipped"), error: qsTr("error") })
    /** Indexes of passed steps the user skipped (1.49). */
    property var skipped: []
    /** Indexes of steps that failed, whether passed, current or upcoming. */
    property var errors: []
    /** Indexes of steps that are done in any order, besides those before `current`. */
    property var reached: []
    /** Steps fire `activated` and take focus. */
    property bool clickable: false
    /** Least width of a step with its label (1.81); a smaller value fits more steps before
     *  the bar turns compact, e.g. 8 steps in 848 px. */
    property real minStepWidth: KanteStyle.unit(110)
    /** How long the text of `celebrate` stays, in ms. */
    property int cheerTime: 4000
    /** The text of `celebrate` while it shows; empty otherwise. */
    readonly property alias cheer: cheerText.text
    /** The name over the text of `celebrate`. */
    readonly property alias cheerAuthor: authorText.text

    /** A step was chosen: click, Return, Enter or Space; only with `clickable`. */
    signal activated(int index)
    /** A step pulses (from `celebrate`); not sent when motion is off. */
    signal celebrated(int index)

    property int _pulse: -1

    /** Pulses step `index` once and shows `text` (and `author` over it) for `cheerTime`. */
    function celebrate(index, text, author) {
        cheerText.text = text || ""
        authorText.text = author || ""
        cheerTimer.restart()
        if (!KanteStyle.animate) {
            return
        }
        // Reset first, so the same step can pulse twice.
        _pulse = -1
        _pulse = index
        celebrated(index)
    }

    property alias spacing: grid.spacing

    /** Width all steps need with their labels: the sum of each step's named width, taken
     *  from its label (laid out whether shown or not), so it follows font changes. It sums
     *  the delegates made so far (the Repeater's `built`): created asynchronously (a Loader,
     *  a view's cache), they come after the count, and itemAt() alone does not notify.
     *  Vertical: the widest step with its label in one line. */
    readonly property real fullWidth: {
        let w = 0
        const made = Math.min(steps.count, repeater.built)
        for (let i = 0; i < made; i++) {
            const it = repeater.itemAt(i)
            const own = it ? it.namedWidth : 0
            w = _vertical ? Math.max(w, own) : w + own
        }
        if (_vertical) {
            return w
        }
        return w + spacing * Math.max(0, steps.count - 1)
    }
    /** Too narrow for every label: only the current step keeps its label. The steps' own
     *  size is fullWidth, whatever they show (1.39), so only a width set from outside (a
     *  layout) makes them compact, and they leave it again when that width grows. */
    readonly property bool compact: !_vertical && width > 0 && width < fullWidth - 0.5
    readonly property bool _vertical: orientation === Qt.Vertical
    readonly property alias count: repeater.count

    implicitWidth: fullWidth
    implicitHeight: grid.implicitHeight

    Accessible.role: Accessible.List

    Timer {
        id: cheerTimer
        interval: steps.cheerTime
        onTriggered: {
            cheerText.text = ""
            authorText.text = ""
        }
    }

    Grid {
        id: grid
        columns: steps._vertical ? 1 : Math.max(1, repeater.count)
        spacing: 2

        Repeater {
            id: repeater
            model: steps.model
            /** Delegates made so far, for fullWidth. */
            property int built: 0
            onItemAdded: built++
            onItemRemoved: built--
            delegate: Item {
                id: step
                required property int index
                required property var modelData
                objectName: "step" + index
                // The pulsing step's halo stays above its neighbours.
                z: steps._pulse === index ? 1 : 0
                readonly property bool passed: index < steps.current
                readonly property bool skippedStep: passed && (steps.skipped || []).indexOf(index) >= 0
                readonly property bool reachedStep: (steps.reached || []).indexOf(index) >= 0
                readonly property bool done: (passed || reachedStep) && !skippedStep && !failed
                readonly property bool now: index === steps.current
                readonly property bool failed: (steps.errors || []).indexOf(index) >= 0
                readonly property string stateKey: failed ? "error" : (skippedStep ? "skipped" : (done ? "done" : (now ? "current" : "upcoming")))
                readonly property real signSize: Math.max(KanteStyle.unit(20), number.implicitHeight + KanteStyle.unit(4))
                readonly property bool named: !steps.compact || now
                /** Width with the label shown; vertical: sign, gap and label side by side. */
                readonly property real namedWidth: steps._vertical
                    ? labelLeft + Math.ceil(label.implicitWidth) + KanteStyle.unit(10)
                    : Math.max(steps.minStepWidth, label.implicitWidth + KanteStyle.unit(24))
                // Vertical: the sign leaves room for the bar; the label's first line is centred
                // to the sign (either may be the taller one with large fonts).
                readonly property real signLeft: KanteStyle.unit(steps._vertical ? 14 : 10)
                readonly property real labelLeft: steps._vertical ? signLeft + signSize + KanteStyle.unit(10) : signLeft
                readonly property real lineHeight: label.contentHeight / Math.max(1, label.lineCount)
                readonly property real labelDrop: Math.max(0, (signSize - lineHeight) / 2)
                readonly property real signDrop: Math.max(0, (lineHeight - signSize) / 2)
                readonly property real blockHeight: Math.max(signDrop + signSize, labelDrop + label.implicitHeight)
                /** Vertical: the space over sign and label, more when a low step is clickable. */
                readonly property real blockTop: Math.max(KanteStyle.unit(8), (height - blockHeight) / 2)
                // Horizontal: the label under the sign. Not read from the label, whose y depends on
                // the height when vertical: turning the steps would loop.
                readonly property real rowLabelTop: KanteStyle.unit(12) + signSize + KanteStyle.unit(2)
                width: !steps._vertical ? (named ? namedWidth : signSize + KanteStyle.unit(20))
                     : (steps.width > 0 ? steps.width : steps.fullWidth)
                height: !steps._vertical
                    ? Math.max(KanteStyle.unit(60), rowLabelTop + label.implicitHeight + KanteStyle.unit(8))
                    : Math.max(steps.clickable ? KanteStyle.unit(44) : 0, blockHeight + 2 * KanteStyle.unit(8))

                /** The word for a state; a failed current step says both, "current, error". */
                function stateWord(key) {
                    return steps.stateNames && steps.stateNames[key] !== undefined ? steps.stateNames[key] : key
                }

                activeFocusOnTab: steps.clickable
                function choose() {
                    // Qt sends the press action to a disabled item too.
                    if (steps.clickable && steps.enabled) {
                        steps.activated(index)
                    }
                }
                Keys.onReturnPressed: choose()
                Keys.onEnterPressed: choose()
                Keys.onSpacePressed: choose()

                Accessible.role: steps.clickable ? Accessible.Button : Accessible.ListItem
                Accessible.onPressAction: choose()
                Accessible.name: steps.stepText.arg(index + 1).arg(steps.model ? steps.model.length : 0) + ": " + modelData
                                 + ", " + (now && stateKey !== "current" ? stateWord("current") + ", " : "") + stateWord(stateKey)

                KanteCard.Box { id: face; anchors.fill: parent; fill: KanteStyle.cardColor }
                Connections {
                    target: steps
                    function on_PulseChanged() {
                        if (steps._pulse === step.index) {
                            pulse.restart()
                        }
                    }
                }
                // The current step: a 2 px outline around the whole step.
                KanteCard.Box {
                    anchors.fill: parent
                    visible: step.now
                    lineWidth: 2
                    line: step.failed ? KanteStyle.negativeTextColor : KanteStyle.accentTextColor
                }
                // Bar: 4 px done or skipped, 6 px current, 2 px upcoming; on top, vertical at the left.
                Rectangle {
                    objectName: "stepBar"
                    readonly property real thickness: KanteStyle.unit(step.now ? 6 : (step.passed || step.reachedStep || step.failed ? 4 : 2))
                    x: steps._vertical ? 0 : face.reach
                    y: steps._vertical ? face.reach : 0
                    width: steps._vertical ? thickness : parent.width - 2 * face.reach
                    height: steps._vertical ? parent.height - 2 * face.reach : thickness
                    color: step.failed ? KanteStyle.negativeTextColor : step.done ? KanteStyle.positiveTextColor
                         : (step.now ? KanteStyle.accentColor : (step.skippedStep ? KanteStyle.mutedTextColor : KanteStyle.frameColor))
                }
                // Sign: check on a filled square (done), number on a filled square (current),
                // number in a hollow square (upcoming).
                Rectangle {
                    id: sign
                    objectName: "stepSign"
                    x: step.signLeft
                    y: steps._vertical ? step.blockTop + step.signDrop : KanteStyle.unit(12)
                    width: step.signSize
                    height: step.signSize
                    color: step.failed ? KanteStyle.negativeTextColor : step.done ? KanteStyle.positiveTextColor : (step.now ? KanteStyle.primaryColor : "transparent")
                    border.width: step.done || step.now || step.failed ? 0 : 1
                    border.color: KanteStyle.mutedTextColor
                    KanteTick {
                        visible: step.done
                        anchors.centerIn: parent
                        width: parent.width - KanteStyle.unit(6)
                        height: width
                        checked: true
                        color: KanteStyle.inkOn(KanteStyle.positiveTextColor)
                    }
                    KanteText {
                        id: number
                        visible: !step.done
                        anchors.centerIn: parent
                        text: step.failed ? "!" : step.skippedStep ? "–" : (step.index + 1 < 10 ? "0" : "") + (step.index + 1)
                        color: step.failed ? KanteStyle.inkOn(KanteStyle.negativeTextColor) : step.now ? KanteStyle.primaryTextColor : KanteStyle.mutedTextColor
                        font: KanteStyle.monoFont(KanteStyle.labelFont().pointSize, step.now || step.failed)
                    }
                }
                // Clickable: a frame under the pointer, brackets for keyboard focus.
                Item {
                    anchors.fill: parent
                    KanteCard.Box {
                        anchors.fill: parent
                        visible: steps.clickable && hover.hovered && !step.now
                        lineWidth: 2
                        line: KanteStyle.frameColor
                    }
                    KanteBrackets {
                        anchors.fill: parent
                        active: steps.clickable && step.activeFocus
                    }
                }
                // `celebrate`: a halo in the positive colour that comes and goes once.
                KanteCard.Box {
                    id: halo
                    z: 1
                    anchors.fill: parent
                    anchors.margins: -KanteStyle.unit(4)
                    lineWidth: 3
                    line: KanteStyle.positiveTextColor
                    opacity: 0
                    SequentialAnimation on opacity {
                        id: pulse
                        running: false
                        NumberAnimation { to: 1; duration: KanteStyle.duration }
                        NumberAnimation { to: 0; duration: KanteStyle.duration * 2 }
                    }
                }
                KanteText {
                    id: label
                    visible: step.named
                    x: step.labelLeft
                    y: steps._vertical ? step.blockTop + step.labelDrop : step.rowLabelTop
                    // Horizontal: its own width, so the step grows with it.
                    width: steps._vertical ? Math.max(0, step.width - x - KanteStyle.unit(10)) : undefined
                    wrapMode: steps._vertical ? Text.Wrap : Text.NoWrap
                    text: KanteStyle.caps(step.modelData, font)
                    Accessible.name: step.modelData
                    color: step.failed ? KanteStyle.negativeTextColor : step.now ? KanteStyle.strongTextColor : KanteStyle.mutedTextColor
                    font: KanteStyle.headingFont(KanteStyle.defaultFont.pointSize)
                }

                HoverHandler {
                    id: hover
                    enabled: steps.clickable
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    enabled: steps.clickable
                    onTapped: {
                        step.forceActiveFocus()
                        step.choose()
                    }
                }
            }
        }
    }

    // The text of `celebrate`: a popup, so it draws over whatever comes later in the page and
    // is not cut by a clipping parent. No focus, no modal, no closing by itself; it follows its
    // parent when the page scrolls, and margins 0 keep it inside the window. For `cheerTime` it
    // takes the clicks on its own area and stays even when the steps are scrolled out of view.
    QQC2.Popup {
        id: bubble
        objectName: "cheerCard"
        parent: steps
        x: 0
        y: grid.implicitHeight + KanteStyle.unit(8)
        visible: cheerText.text.length > 0
        modal: false
        focus: false
        closePolicy: QQC2.Popup.NoAutoClose
        padding: 0
        margins: 0
        width: Math.min(Math.max(cheerText.implicitWidth, authorText.implicitWidth) + KanteStyle.unit(32),
                        Math.max(steps.width, KanteStyle.unit(160)))
        height: bubbleColumn.implicitHeight + KanteStyle.unit(22)
        enter: null
        exit: null
        background: KanteCard {
            color: KanteStyle.cardColor
            barColor: KanteStyle.accentColor
        }
        contentItem: Item {
            Accessible.role: Accessible.AlertMessage
            Accessible.name: (authorText.text.length > 0 ? authorText.text + ": " : "") + cheerText.text
            Column {
                id: bubbleColumn
                x: KanteStyle.unit(16)
                y: KanteStyle.unit(14)
                width: parent.width - KanteStyle.unit(32)
                KanteText {
                    id: authorText
                    visible: text.length > 0
                    width: parent.width
                    color: KanteStyle.mutedTextColor
                    font: KanteStyle.smallFont
                }
                KanteText {
                    id: cheerText
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: KanteStyle.strongTextColor
                    font: KanteStyle.studyFont()
                }
            }
        }
    }
}
