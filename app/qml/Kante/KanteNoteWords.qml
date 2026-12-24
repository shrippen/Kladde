import QtQuick

/**
 * The words of the note views, without a look: note states, playing techniques and their results,
 * deviations in cents, rehearsal marks. KanteStyle holds the one instance and hands every name on
 * (`KanteStyle.noteStateNames`), so an app sets its translations and reads the texts there.
 */
QtObject {
    /** Words for the note states (screen readers, legends); an app sets its translations once. */
    property var noteStateNames: ({
        pending: qsTr("Open"), hit: qsTr("Hit"), wrong: qsTr("Wrong note"),
        missed: qsTr("Missed"), early: qsTr("Too early"), late: qsTr("Too late"), offpitch: qsTr("Off pitch")
    })
    /** Unit after a cents value ("+32 ct"); an app may translate it. */
    property string centsUnit: "ct"
    /** A deviation in cents as text: "+32 ct", "−18 ct" (true minus), "0 ct"; "" when not a number. */
    function centsText(cents) {
        var c = Number(cents)
        if (cents === undefined || cents === null || cents === "" || !isFinite(c)) {
            return ""
        }
        var r = Math.round(c)
        return (r < 0 ? "\u2212" : r > 0 ? "+" : "") + Math.abs(r) + " " + centsUnit
    }
    function noteStateName(state) {
        var n = noteStateNames && noteStateNames[state]
        return n !== undefined ? String(n) : String(noteStateNames && noteStateNames.pending || "")
    }
    /**
     * Words for playing techniques (Kante 1.31, KanteTechniqueMark): keys slide, hammer, pull,
     * slap, pop, ghost, dead (1.32, a dead note). An app sets its translations once, like
     * noteStateNames.
     */
    property var techniqueNames: ({
        slide: qsTr("Slide"), hammer: qsTr("Hammer-on"), pull: qsTr("Pull-off"), slap: qsTr("Slap"), pop: qsTr("Pop"), ghost: qsTr("Ghost Note"),
        dead: qsTr("Dead Note")
    })
    /** Name of a technique key; "" for an unknown key. */
    function techniqueName(key) {
        var n = techniqueNames && techniqueNames[key]
        return n !== undefined ? String(n) : ""
    }
    /** Words for how a technique was played (1.31): played, other, unheard. */
    property var techniqueResultNames: ({
        played: qsTr("Technique played"), other: qsTr("Other technique"), unheard: qsTr("Technique not heard")
    })
    /** Name of a technique result; "" for none or an unknown one. */
    function techniqueResultName(r) {
        var n = techniqueResultNames && techniqueResultNames[r]
        return n !== undefined ? String(n) : ""
    }
    /**
     * Screen-reader text of technique results (1.31): "Technique played 3, Other technique 1"
     * from counts by result; "" when there are none.
     */
    function techniqueCountsText(counts) {
        var parts = []
        ;["played", "other", "unheard"].forEach(function (r) {
            if (counts && counts[r]) {
                parts.push(techniqueResultName(r) + " " + counts[r])
            }
        })
        return parts.join(", ")
    }
    /**
     * Rehearsal marks (Kante 1.50): the part names of one bar as one label. A name or a list
     * of names; blanks and repeats are left out, the rest joined with " · ":
     *   "Intro"                 "Intro"
     *   ["Refrain", "B"]        "Refrain · B"
     *   undefined, [], [""]     ""
     */
    function rehearsalText(names) {
        if (names === undefined || names === null) {
            return ""
        }
        // A list from QML or C++ is not always a JS Array: test for a length.
        const list = typeof names === "string" || names.length === undefined ? [names] : names
        const out = []
        for (let i = 0; i < list.length; i++) {
            const n = list[i] === undefined || list[i] === null ? "" : String(list[i]).trim()
            if (n !== "" && out.indexOf(n) < 0) {
                out.push(n)
            }
        }
        return out.join(" \u00b7 ")
    }
    /** A rehearsal mark for screen readers (1.50), %1 the label: "Part Refrain · B". An app translates it once. */
    property string partText: qsTr("Part %1")
}
