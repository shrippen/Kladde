import QtQuick
import "."

/**
 * A note of KanteTabLane and KanteKeyLane, without a look: what setNoteState and
 * setTechniqueResult changed (put here by KanteNoteState's `drawnNotes`), and whether its mark
 * still moves. Not for apps.
 */
Item {
    id: note

    /** Set by setNoteState; "" = the state in `notes`. */
    property string override: ""
    /** Set by setNoteState with cents; NaN = the cents in `notes`. */
    property real overrideCents: NaN
    /** Set by setTechniqueResult; "-" = the result in `notes` (1.31). */
    property string techniqueOverride: "-"
    /** The state as drawn; bound by the lane. */
    property string st: "pending"

    // Set once the note is built: a state changed after that moves its mark,
    // a mark built with the note (a lane rebuilt, resized) stays still.
    property bool live: false
    // The note's mark is loaded later than the note (asynchronously, or once its head is in
    // view): a state changed just now still moves it then, an old one does not.
    property bool fresh: false

    Component.onCompleted: live = true
    onStChanged: {
        if (live) {
            fresh = true
            freshTimer.restart()
        }
    }

    Timer {
        id: freshTimer
        interval: KanteStyle.durationSlow
        onTriggered: note.fresh = false
    }
}
