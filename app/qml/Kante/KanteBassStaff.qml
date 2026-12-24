import QtQuick
import QtQuick.Shapes
import "."

/**
 * Notation in the bass clef, one voice (Kante 1.23, for Kontra). Glyphs from Bravura
 * (SMuFL, SIL OFL, fonts/OFL-Bravura.txt): clef, key and time signatures, noteheads,
 * flags, rests, accidentals, dots. Drawn here: staff and ledger lines, stems (up below
 * the middle line, down from it), beams within a beat (eighths and shorter; a dotted
 * quarter in 6/8, 9/8, 12/8), ties and the triplet 3 over a beamed group.
 *
 *   notes      [{time, beats, midi, state, tied, cents}], sorted by time; time in seconds,
 *              beats = duration in quarters (1.5 dotted quarter, 1/3 eighth triplet),
 *              tied: tied to the next note (same pitch), state as KanteTabLane
 *              ("offpitch" with its `cents` beside the sign, 1.27)
 *              technique, techniqueResult (1.31) as KanteTabLane: the tab sign above the
 *              staff, under the state sign (KanteTechniqueMark); setTechniqueResult(index,
 *              result) changes a result without a new layout
 *   rests      [{time, beats}]
 *   bars       [{time, number, numerator, denominator, keyFifths, chord}] (numbers or a missing
 *              signature keep the previous one; 4/4 at first); the time signature shows
 *              on the first bar of the page and where it changes.
 *              keyFifths (1.27, also read as key_fifths): the key from this bar on; a
 *              new key signature shows where it changes (after a thin double bar line).
 *              Naturals stand only alone: a change to C shows naturals for the old key;
 *              any other change shows just the new key, read as a new section without
 *              cancelling the old one. A change at the start of a line shows at the
 *              start of that line.
 *              chord (1.27): a chord symbol at the start of the bar
 *              number (1.28): the bar's label, e.g. the written bar number (unrolled
 *              repeats read "5, 6, 5, 6"); a number or a string, left out: index + 1
 *              section (1.50): the part that starts with the bar ("Refrain", "B", or a
 *              list ["Refrain", "B"] → "Refrain · B"), a rehearsal mark
 *              (KanteRehearsalMark) on top of the line, cut short before the next mark;
 *              with sections the staff moves down by their row. Screen readers hear the
 *              part of the current bar ("Part Refrain · B", KanteStyle.partText)
 *   chords     (1.27) [{time, text}]: chord symbols at a time in seconds, above the staff
 *              over the note at that time; with the chords of `bars`, sorted by time.
 *              "#" shows as ♯, a "b" after a note letter or before a digit as ♭
 *              ("Bb7" B♭7, "C7b9" C7♭9); the rest is shown as given
 *   keyFifths  key signature: 1..7 sharps, -1..-7 flats; notes are spelled in the key
 *              (else sharps in sharp keys, flats in flat keys), an accidental holds to
 *              the end of the bar. The key of the first bar unless it sets its own
 *   position   the current time in seconds
 *   marks      Full, Quiet (notes in the text colour, small muted signs) or Off;
 *              setNoteState(index, state[, cents]) / resetStates() change states
 *              without a new layout
 *   showCents  the cents beside offpitch signs (Full marks only; default true)
 *   loopStart, loopEnd  loop range in seconds, -1 for none (1.35): a tint with bracket
 *              edges as on KanteTabLane, one part per line; a loop that runs on to the
 *              next line is open at the line end and goes on there without bracket. An
 *              edge on a bar start or end sits on the bar line
 *
 * Pages line by line as KanteTabStaff: the top line holds the current bar, `systems - 1`
 * lines preview. The current note sits on a selection band, states show above the staff
 * (KanteNoteMark) and in the note's colour; chord symbols sit between them and the staff
 * (the staff moves down by their row only when there are chord symbols). Spacing within a bar follows time. Sizes
 * come from `staffSpace` (KanteStyle.unit, so it scales with the platform), readable
 * at 200 %. Each line is laid out once, not per frame.
 */
Item {
    id: staff

    enum Marks {
        Full,
        Quiet,
        Off
    }

    property var notes: []
    property var rests: []
    property var bars: []
    property int keyFifths: 0
    /** Chord symbols [{time, text}] (Kante 1.27); bars can carry one each as `chord`. */
    property var chords: []
    property real position: 0
    /** Loop range in seconds, -1 for none (1.35). */
    property real loopStart: -1
    property real loopEnd: -1
    property int barsPerSystem: 0
    property int systems: 1
    /** The tablature under this notation (1.86), see KanteTabStaff.alignTo. */
    property var alignTo: null
    property bool cursor: true
    /** Distance of two staff lines. */
    property real staffSpace: KanteStyle.unit(10)
    property real minBarWidth: staffSpace * 18
    property string accessibleName: qsTr("Notes, bass clef")
    property string barText: qsTr("Bar %1 of %2")
    /** The chord at the position in the screen-reader description; %1 the symbol. */
    property string chordText: qsTr("Chord %1")
    /** Note names for screen readers (C D E F G A B; in German H for B) and the accidental signs (German "is", "es"). */
    property var letterNames: ["C", "D", "E", "F", "G", "A", qsTr("B", "note name")]
    property string sharpText: qsTr("♯")
    property string flatText: qsTr("♭")
    /**
     * How note states show (Kante 1.24): Full (state colour and sign), Quiet (notes in the
     * text colour, small muted signs that tell the state by shape: Kontra's play mode),
     * Off (no states).
     */
    property int marks: KanteBassStaff.Marks.Full
    /** Counts state changes made with setNoteState / resetStates (and new note lists). */
    readonly property int stateRevision: noteState.revision
    /** Cents beside the sign of an offpitch note (Kante 1.27), in Full marks. */
    property bool showCents: true

    // The states of the notes, apart from `notes` (see KanteNoteState).
    KanteNoteState {
        id: noteState
        hidden: staff.marks === KanteBassStaff.Marks.Off
    }

    /** Sets how the technique of one note was played (Kante 1.31): "", "played", "other", "unheard". */
    function setTechniqueResult(index, result) {
        noteState.setTechniqueResult(index, result)
    }
    /** The technique result of note i: as set with setTechniqueResult, else from `notes`. */
    function techniqueResultOf(i) {
        return noteState.techniqueResultOf(i)
    }
    /** "Technique played 3, Other technique 1" over all notes (screen readers). Depends on stateRevision. */
    function techniqueSummary(revision) {
        return noteState.techniqueSummary(revision)
    }

    /**
     * Sets the state of one note without reassigning `notes` (no new layout, only colours and
     * signs). `cents` (optional, 1.27): how far an offpitch note was off; left out, the
     * note's `cents` in `notes` holds.
     */
    function setNoteState(index, state, cents) {
        noteState.setNoteState(index, state, cents)
    }
    /** Back to the states in `notes`. */
    function resetStates() {
        noteState.resetStates()
    }
    /** The cents of note i (offpitch): as set with setNoteState, else from `notes`; NaN for none. */
    function centsOf(i) {
        return noteState.centsOf(i)
    }
    /** The state of note i: as set with setNoteState, else from `notes`. */
    function stateOf(i) {
        return noteState.stateOf(i)
    }
    /** The state as shown: "pending" when marks are Off. Depends on stateRevision. */
    function shownState(i, revision) {
        return noteState.shownState(i, revision)
    }
    onNotesChanged: {
        noteState.notes = notes
        calm = true
        calmTimer.restart()
    }
    // New notes get their states again from the app (Kontra transposes during a run): those
    // marks stay still for a moment instead of all moving at once (review #155).
    property bool calm: false
    Timer { id: calmTimer; interval: 500; onTriggered: staff.calm = false }

    readonly property real sp: Math.max(4, layoutSpacing)
    readonly property int currentIndex: frame.lastAtOrBefore(notes, position)
    readonly property var barList: normalizeBars(bars, notes, rests, keyFifths)
    /** Every chord symbol, from `chords` and the bars: [{time, text}] sorted by time. */
    readonly property var chordList: collectChords(chords, barList)
    readonly property bool hasChords: chordList.length > 0
    readonly property int currentBar: frame.barAt(barList, position)
    // Wide enough for the widest key a line can start with (with the naturals of a change).
    readonly property real ownHeaderWidth: sp * (4.2 + maxHeaderKey(barList) * 1.1 + 3.0)
    readonly property real ownPadRight: sp * 1.4
    readonly property var gridInputs: [sp, barList]
    readonly property real headerWidth: frame.sharedHeader
    readonly property int perSystem: barsPerSystem > 0 ? barsPerSystem
        : Math.max(1, Math.floor((layoutSize.width - headerWidth) / Math.max(1, layoutMinBarWidth)))
    readonly property int firstBar: Math.max(0, Math.floor(currentBar / perSystem) * perSystem)
    readonly property real barWidth: (layoutSize.width - headerWidth) / perSystem
    /** Any bar with a section: then a row for the rehearsal marks on top (1.50). */
    readonly property bool hasSections: barList.some(function (b) { return b.section !== "" })
    readonly property real sectionRow: hasSections ? markProbe.implicitHeight + sp * 0.5 : 0
    readonly property real staffTop: sectionRow + sp * (hasChords ? 7.5 : 5.5)
    readonly property real systemHeight: staffTop + sp * 4 + sp * 5
    implicitWidth: KanteStyle.unit(720)
    implicitHeight: Math.ceil(systemHeight * Math.max(1, systems))

    /**
     * Wait after the last change of size, spacing or bar width before laying out again
     * (1.81), in ms: while a window is dragged the drawn lines stay, then they move to their
     * new place once. 0 (default): at once.
     */
    property int settleMs: 0
    /** The size the layout uses: the item's, taken over at once or `settleMs` after it changed. */
    readonly property size layoutSize: frame.layoutSize
    /** The spacing the layout uses: `staffSpace`, taken over with the size (a new spacing that
     *  comes with a resize, e.g. a presentation going full screen, lays out once). */
    readonly property real layoutSpacing: frame.layoutSpacing
    /** The bar width the layout uses: `minBarWidth`, taken over with the size too (it may
     *  follow the spacing, e.g. `staffSpace * 18`). */
    readonly property real layoutMinBarWidth: frame.layoutMinBarWidth
    /** Shown long enough that its room has settled: before, a change of the room (a page still
     *  laying out) lands at once instead of growing in (Kontra 12.11.). */
    readonly property bool grown: frame.grown

    // Line layouts by line index (1.81), kept by the frame: a line keeps its layout while it
    // stays in view, so a page turn lays out only the line that comes in.
    readonly property var lineCache: frame.lineCache
    readonly property int lineRevision: frame.lineRevision
    readonly property var emptyLayout: ({ rects: [], polys: [], ties: [], glyphs: [], marks: [], techniques: [],
                                          sections: [], boxes: ({}) })
    readonly property var lineInputs: [layoutSize, perSystem, sp, systemHeight, headerWidth, barWidth, staffTop,
                                       notes, rests, barList, chordList, frame.partnerInputs]

    KanteStaffFrame {
        id: frame
        staff: staff
        alignTo: staff.alignTo
        width: staff.width
        height: staff.height
        spacing: staff.staffSpace
        minBarWidth: staff.minBarWidth
        settleMs: staff.settleMs
        perSystem: staff.perSystem
        firstBar: staff.firstBar
        headerWidth: staff.headerWidth
        barWidth: staff.barWidth
        systems: Math.max(1, staff.systems)
        barCount: staff.barList.length
        inputs: staff.lineInputs
        layoutLine: staff.layoutLine
    }
    function layoutLine(first, per) {
        return computeLayout(first, per, layoutSize.width, sp, notes, rests, barList, chordList)
    }
    // The first lines at once: a staff shows its notes from the first frame.
    Component.onCompleted: {
        frame.takeSize()
        frame.syncLines()
        lineView.forceLayout()
    }

    Accessible.role: Accessible.Chart
    Accessible.name: accessibleName
    Accessible.description: {
        let d = barText.arg(barList.length ? barList[currentBar].number : 1).arg(barList.length)
        const part = frame.times.partOf(barList, currentBar)
        if (part !== "") {
            d += ", " + KanteStyle.partText.arg(part)
        }
        const ch = chordAt(position)
        if (ch !== "") {
            d += ", " + chordText.arg(ch)
        }
        // notes can change before currentIndex follows (e.g. emptied while playing)
        const n = currentIndex >= 0 ? notes[currentIndex] : undefined
        if (n) {
            d += ", " + pitchName(Number(n.midi), barList.length ? barList[currentBar].key : keyFifths)
                + " (" + KanteStyle.noteStateName(shownState(currentIndex, stateRevision)) + noteState.centsSuffix(currentIndex, stateRevision) + ")"
        }
        const t = techniqueSummary(stateRevision)
        if (t !== "") {
            d += ", " + t
        }
        return d
    }

    FontLoader { id: music; source: Qt.resolvedUrl("fonts/Bravura.otf") }

    // ── Pitch ────────────────────────────────────────────────────────
    readonly property var letterPc: [0, 2, 4, 5, 7, 9, 11]
    function keyAlter(letter, fifths) {
        var sharps = [3, 0, 4, 1, 5, 2, 6], flats = [6, 2, 5, 1, 4, 0, 3]
        var f = Math.max(-7, Math.min(7, fifths))
        for (var i = 0; i < Math.abs(f); i++) {
            if ((f > 0 ? sharps : flats)[i] === letter) {
                return f > 0 ? 1 : -1
            }
        }
        return 0
    }
    /** {letter 0..6 (C..B), alter -1/0/1, octave, pos} of a MIDI pitch in the key; pos 0 = bottom line (G2). */
    function spell(midi, fifths) {
        var pc = ((midi % 12) + 12) % 12
        var best = null
        for (var pass = 0; pass < 3 && !best; pass++) {
            for (var l = 0; l < 7 && !best; l++) {
                var a = pc - letterPc[l]
                if (a > 6) a -= 12
                if (a < -6) a += 12
                if (Math.abs(a) > 1) continue
                if ((pass === 0 && a === keyAlter(l, fifths) )
                        || (pass === 1 && a === 0)
                        || (pass === 2 && a === (fifths < 0 ? -1 : 1))) {
                    best = { letter: l, alter: a }
                }
            }
        }
        if (!best) {
            best = { letter: 0, alter: 0 }
        }
        best.octave = Math.floor((midi - best.alter) / 12) - 1
        best.pos = best.octave * 7 + best.letter - 18
        return best
    }
    function pitchName(midi, fifths) {
        if (isNaN(midi)) {
            return ""
        }
        var s = spell(midi, fifths === undefined ? keyFifths : fifths)
        var name = String(letterNames[s.letter])
        return name + (s.alter > 0 ? sharpText : s.alter < 0 ? flatText : "") + s.octave
    }
    /** Note value of a duration in quarters: {type 0 whole .. 5 32nd, dots, triplet}. */
    function valueOf(beats) {
        var b = Number(beats) || 0
        var bases = [4, 2, 1, 0.5, 0.25, 0.125]
        for (var i = 0; i < bases.length; i++) {
            if (Math.abs(b - bases[i]) < 1e-3) return { type: i, dots: 0, triplet: false }
            if (Math.abs(b - bases[i] * 1.5) < 1e-3) return { type: i, dots: 1, triplet: false }
            if (Math.abs(b - bases[i] * 1.75) < 1e-3) return { type: i, dots: 2, triplet: false }
            if (Math.abs(b - bases[i] * 2 / 3) < 1e-3) return { type: i, dots: 0, triplet: true }
        }
        for (var k = 0; k < bases.length; k++) {
            if (b >= bases[k]) return { type: k, dots: 0, triplet: false }
        }
        return { type: 5, dots: 0, triplet: false }
    }

    // ── Time ─────────────────────────────────────────────────────────
    /**
     * The bars with their signatures and `end`, up to the last note: bars for notes past the
     * given ones are added, each as long as the last.
     */
    function normalizeBars(list, ns, rs, fifths) {
        const out = readBars(list, fifths)
        const spq = guessTempo(ns)
        const lastEnd = lastSound(ns, rs, spq)
        fillBars(out, spq, lastEnd)

        // The part in effect: this bar's section or the last one before it (1.50).
        for (let p = 0; p < out.length; p++) {
            out[p].part = frame.times.partAt(out, p, out[p].section)
        }
        return frame.joinedEnd(out, list ? list.length : 0, ns, rs, lastEnd)
    }
    /** The given bars without `end`; one 4/4 bar at 0 when none are given. */
    function readBars(list, fifths) {
        var out = [], num = 4, den = 4
        var key = clampKey(fifths)
        for (var i = 0; list && i < list.length; i++) {
            var o = typeof list[i] === "object" && list[i] !== null ? list[i] : { time: list[i] }
            var changed = i === 0
            if (o.numerator && o.denominator && (o.numerator !== num || o.denominator !== den)) {
                num = Number(o.numerator)
                den = Number(o.denominator)
                changed = true
            }
            var fromKey = key
            key = keyFrom(o, fromKey)
            out.push({ time: Number(o.time) || 0, num: num, den: den, changed: changed,
                       key: key, fromKey: fromKey, keyChanged: i > 0 && key !== fromKey,
                       chord: o.chord !== undefined && o.chord !== null ? String(o.chord) : "",
                       number: frame.barLabel(o, i), section: KanteStyle.rehearsalText(o.section), part: "" })
        }
        if (out.length === 0) {
            out.push({ time: 0, num: 4, den: 4, changed: true, key: key, fromKey: key, keyChanged: false, chord: "", number: "1",
                       section: "", part: "" })
        }
        return out
    }
    /** The key from bar `o` on (keyFifths, or key_fifths as a Rust or Python app names it), else `key`. */
    function keyFrom(o, key) {
        const k = o.keyFifths !== undefined ? o.keyFifths : o.key_fifths
        if (k === undefined || k === null || k === "" || isNaN(Number(k))) {
            return key
        }
        return clampKey(k)
    }
    /**
     * Seconds per quarter, from the notes (median of time step / beats; 0.5 without): sizes a
     * bar when none or only the start of the last one is given.
     */
    function guessTempo(ns) {
        const steps = []
        for (let k = 0; ns && k + 1 < ns.length; k++) {
            const beats = Number(ns[k].beats) || 0
            if (beats > 0 && Number(ns[k + 1].time) > Number(ns[k].time)) {
                steps.push((Number(ns[k + 1].time) - Number(ns[k].time)) / beats)
            }
        }
        steps.sort(function (a, b) { return a - b })
        return steps.length ? steps[Math.floor(steps.length / 2)] : 0.5
    }
    /** When the last note or rest ends, at `spq` seconds per quarter. */
    function lastSound(ns, rs, spq) {
        let end = 0
        for (let k = 0; ns && k < ns.length; k++) {
            end = Math.max(end, Number(ns[k].time) + (Number(ns[k].beats) || 0) * spq)
        }
        for (let r = 0; rs && r < rs.length; r++) {
            end = Math.max(end, Number(rs[r].time) + (Number(rs[r].beats) || 0) * spq)
        }
        return end
    }
    /** Sets each bar's `end` and adds bars of the last one's length until `lastEnd`. */
    function fillBars(bars, spq, lastEnd) {
        const given = bars.length
        for (let j = 0; j + 1 < given; j++) {
            bars[j].end = bars[j + 1].time
        }

        const last = bars[given - 1]
        const len = given > 1 ? last.time - bars[given - 2].time : last.num * 4 / last.den * spq
        last.end = last.time + len
        while (len > 0 && bars[bars.length - 1].end < lastEnd - 1e-3) {
            const prev = bars[bars.length - 1]
            bars.push({ time: prev.end, end: prev.end + len, num: prev.num, den: prev.den, changed: false,
                        key: prev.key, fromKey: prev.key, keyChanged: false, chord: "",
                        number: isNaN(Number(prev.number)) ? String(bars.length + 1) : String(Number(prev.number) + 1),
                        section: "", part: "" })
        }
    }
    function clampKey(k) {
        return Math.max(-7, Math.min(7, Math.round(Number(k) || 0)))
    }
    /**
     * The signs of a key signature going from key `from` to `to`, left to right.
     * [{pos, sign: 1 sharp, -1 flat, 0 natural}], pos as in spell() (0 = bottom line).
     * Naturals never mix with new signs (owner's rule, 1.27): only a change to C shows
     * naturals, for all of the old key; every other change shows just the new key.
     */
    function keySigns(from, to) {
        var sharpPos = [6, 3, 7, 4, 1, 5, 2], flatPos = [2, 5, 1, 4, 0, 3, -1]
        var out = []
        if (from !== to && from !== 0 && to === 0) {
            for (var c = 0; c < Math.abs(from); c++) {
                out.push({ pos: (from > 0 ? sharpPos : flatPos)[c], sign: 0 })
            }
        }
        for (var k = 0; k < Math.abs(to); k++) {
            out.push({ pos: (to > 0 ? sharpPos : flatPos)[k], sign: to > 0 ? 1 : -1 })
        }
        return out
    }
    /** The most key signs a line can start with (the header is that wide on every line). */
    function maxHeaderKey(bl) {
        var m = 0
        for (var i = 0; bl && i < bl.length; i++) {
            m = Math.max(m, bl[i].keyChanged ? keySigns(bl[i].fromKey, bl[i].key).length : Math.abs(bl[i].key))
        }
        return m
    }
    /** "Bb7" -> "B♭7", "F#m" -> "F♯m", "C7b9" -> "C7♭9". */
    function chordLabel(t) {
        return String(t).replace(/#/g, "\u266F").replace(/([A-G])b/g, "$1\u266D").replace(/b(?=\d)/g, "\u266D")
    }
    function collectChords(list, bl) {
        var out = []
        for (var b = 0; bl && b < bl.length; b++) {
            if (bl[b].chord !== "") {
                out.push({ time: bl[b].time, text: bl[b].chord })
            }
        }
        for (var i = 0; list && i < list.length; i++) {
            var c = list[i]
            if (c && c.text !== undefined && String(c.text) !== "") {
                out.push({ time: Number(c.time) || 0, text: String(c.text) })
            }
        }
        out.sort(function (a, b) { return a.time - b.time })
        return out
    }
    /** The chord symbol in force at time t ("" before the first). */
    function chordAt(t) {
        var c = ""
        for (var i = 0; i < chordList.length && chordList[i].time <= t + 1e-6; i++) {
            c = chordList[i].text
        }
        return c
    }
    /** The loop on the line that starts at bar `first` (see KanteStaffFrame.cutLoop). */
    function loopLayout(first, per, w, bl, from, to) {
        return frame.cutLoop(first, per, w, bl, from, to, xOf)
    }
    function padLeft(b) {
        // The other staff may ask before both have their new bars.
        var bar = barList[Math.min(b, barList.length - 1)]
        var midLine = (b - firstBar) % perSystem !== 0 && b !== firstBar
        var showTime = bar.changed && midLine
        var keyCount = bar.keyChanged && midLine ? keySigns(bar.fromKey, bar.key).length : 0
        return sp * (2.0 + (keyCount > 0 ? keyCount * 1.1 + 1.6 : 0) + (showTime ? 2.4 : 0))
    }
    function xOf(t, b) {
        return frame.xOf(barList, t, b)
    }
    function yOf(pos) {
        return staffTop + sp * 4 - pos * sp / 2
    }

    // ── Layout ───────────────────────────────────────────────────────
    /** The layout of the line that starts at bar `first`; positions count within the line. */
    function computeLayout(first, per, w, sp, ns, rs, bl, cl) {
        var L = { glyphs: [], rects: [], polys: [], ties: [], marks: [], techniques: [], sections: [], boxes: {} }
        if (w <= 0 || bl.length === 0) {
            return L
        }
        var G = { clef: "", sharp: "", flat: "", natural: "", dot: "",
                  heads: ["", "", "", "", "", ""],
                  rests: ["", "", "", "", "", ""],
                  flagsUp: ["", "", "", "", "", ""], flagsDown: ["", "", "", "", "", ""] }
        var lineT = Math.max(1, Math.round(sp * 0.13)), stemW = Math.max(1, Math.round(sp * 0.12))
        var ledgerT = Math.max(1, Math.round(sp * 0.16))
        var last = Math.min(bl.length - 1, first + per - 1)
        var c = { first: first, per: per, w: w, sp: sp, ns: ns, rs: rs, bl: bl, cl: cl, L: L, G: G, last: last,
                  lineT: lineT, stemW: stemW, ledgerT: ledgerT, from: bl[first].time, to: bl[last].end }
        layoutFrame(c)
        layoutSections(c)
        layoutChords(c)
        layoutRests(c)
        const items = layoutNotes(c)
        layoutBeams(c, items)
        layoutTies(c, items)
        return L
    }
    /** Staff lines, clef, key signatures, time signatures and bar lines. */
    function layoutFrame(c) {
        const first = c.first, sp = c.sp, bl = c.bl, L = c.L, G = c.G, lineT = c.lineT
        // Staff, clef, key, bars.
        const used = c.last - first + 1
        var right = headerWidth + used * barWidth
        for (var l = 0; l < 5; l++) {
            L.rects.push({ x: sp * 0.4, y: yOf(l * 2) - lineT / 2, w: right - sp * 0.4, h: lineT, ink: "line" })
        }
        L.rects.push({ x: sp * 0.4, y: yOf(8), w: Math.max(1, Math.round(sp * 0.16)), h: sp * 4, ink: "" })
        L.glyphs.push({ x: sp * 0.9, y: yOf(6), g: G.clef, ink: "" })
        // The line's key; a change right here also shows its naturals.
        var lineBar = bl[first]
        var ks = keySigns(lineBar.keyChanged ? lineBar.fromKey : lineBar.key, lineBar.key)
        for (var k = 0; k < ks.length; k++) {
            L.glyphs.push({ x: sp * (4.2 + k * 1.1), y: yOf(ks[k].pos), g: signGlyph(c, ks[k].sign), ink: "" })
        }
        // The time signature at the start of the piece and where it changes, as printed.
        if (first === 0 || bl[first].changed) {
            drawTimeSig(c, bl[first], sp * (4.2 + ks.length * 1.1 + 1.3))
        }
        for (var ci = 0; ci < used; ci++) {
            layoutBar(c, ci)
        }
    }
    /** One bar: closing bar line, number, and a key or time signature that changes in it. */
    function layoutBar(c, ci) {
        const sp = c.sp, bl = c.bl, L = c.L
        var bi = c.first + ci
        var bx = headerWidth + ci * barWidth
        var endX = bx + barWidth
        var finalBar = bi === bl.length - 1
        L.rects.push({ x: endX - (finalBar ? sp * 0.9 : Math.max(1, Math.round(sp * 0.16))), y: yOf(8),
                       w: Math.max(1, Math.round(sp * 0.16)), h: sp * 4, ink: "" })
        if (finalBar) {
            L.rects.push({ x: endX - sp * 0.5, y: yOf(8), w: sp * 0.5, h: sp * 4, ink: "" })
        } else if (bl[bi + 1].keyChanged) {
            // A thin double bar line before a new key.
            L.rects.push({ x: endX - Math.max(1, Math.round(sp * 0.16)) - sp * 0.45, y: yOf(8),
                           w: Math.max(1, Math.round(sp * 0.16)), h: sp * 4, ink: "" })
        }
        L.glyphs.push({ x: bx + sp * 0.2, y: yOf(8) - sp * 1.0, g: "", text: bl[bi].number, ink: "muted" })
        var midKey = ci > 0 && bl[bi].keyChanged ? keySigns(bl[bi].fromKey, bl[bi].key) : []
        for (var mk = 0; mk < midKey.length; mk++) {
            L.glyphs.push({ x: bx + sp * (1.2 + mk * 1.1), y: yOf(midKey[mk].pos), g: signGlyph(c, midKey[mk].sign), ink: "" })
        }
        if (ci > 0 && bl[bi].changed) {
            drawTimeSig(c, bl[bi], bx + sp * (midKey.length > 0 ? 1.2 + midKey.length * 1.1 + 1.2 : 1.6))
        }
    }
    function signGlyph(c, sign) { return sign > 0 ? c.G.sharp : sign < 0 ? c.G.flat : c.G.natural }
    function drawDigits(c, n, x, y) {
        const s = String(n)
        for (var i = 0; i < s.length; i++) {
            c.L.glyphs.push({ x: x + (i - s.length / 2) * c.sp * 1.8 , y: y, g: String.fromCharCode(0xE080 + Number(s[i])), ink: "" })
        }
    }
    function drawTimeSig(c, bar, x) {
        drawDigits(c, bar.num, x, yOf(6))
        drawDigits(c, bar.den, x, yOf(2))
    }
    /** Rehearsal marks. */
    function layoutSections(c) {
        c.L.sections = frame.sections(c.bl, c.first, c.last, c.sp * 0.2, c.sp * 0.6)
    }
    /** Chord symbols. */
    function layoutChords(c) {
        const sp = c.sp, cl = c.cl, L = c.L, from = c.from, to = c.to
        // Chord symbols: above the staff, left-aligned over the note at their time; one
        // that would run into the previous one moves right.
        var chordRight = 0
        for (var ci = 0; cl && ci < cl.length; ci++) {
            var ct = cl[ci].time
            if (ct < from - 1e-6 || ct >= to - 1e-6) continue
            var cb = frame.barAt(barList, ct)
            var label = chordLabel(cl[ci].text)
            var cx = Math.max(xOf(ct, cb) - sp * 0.6, chordRight + sp * 0.8)
            L.glyphs.push({ x: cx, y: sectionRow + sp * 3.2, g: "", text: label, ink: "chord", chord: true })
            chordRight = cx + label.length * sp * 0.95
        }
    }
    /** Rests. */
    function layoutRests(c) {
        const first = c.first, per = c.per, sp = c.sp, rs = c.rs, bl = c.bl, L = c.L, G = c.G, from = c.from, to = c.to
        // Rests.
        for (var r = 0; rs && r < rs.length; r++) {
            var rt = Number(rs[r].time)
            if (rt < from - 1e-6 || rt >= to - 1e-6) continue
            var rb = frame.barAt(barList, rt)
            var rv = valueOf(rs[r].beats)
            var fullBar = Math.abs(Number(rs[r].beats) - bl[rb].num * 4 / bl[rb].den) < 1e-3
            var rx = fullBar ? headerWidth + ((rb - first) % per + 0.5) * barWidth - sp * 0.6 : xOf(rt, rb) - sp * 0.5
            var rtype = fullBar ? 0 : rv.type
            L.glyphs.push({ x: rx, y: yOf(rtype === 0 ? 6 : 4), g: G.rests[rtype], ink: "" })
            for (var rd = 0; rd < rv.dots && !fullBar; rd++) {
                L.glyphs.push({ x: rx + sp * (1.5 + rd * 0.5), y: yOf(5), g: G.dot, ink: "" })
            }
        }
    }
    /** Heads, accidentals, dots and ledger lines of the notes on show; the items stems and beams follow. */
    function layoutNotes(c) {
        const sp = c.sp, ns = c.ns, bl = c.bl, L = c.L, G = c.G, from = c.from, to = c.to
        // Notes: heads, accidentals, dots, ledger lines; stems and beams after grouping.
        var items = []
        var acc = {}, accBar = -1
        for (var i = 0; ns && i < ns.length; i++) {
            var n = ns[i]
            var t = Number(n.time)
            if (t < from - 1e-6 || t >= to - 1e-6) continue
            var b = frame.barAt(barList, t)
            if (b !== accBar) {
                acc = {}
                accBar = b
            }
            var midi = Number(n.midi)
            var f = bl[b].key
            var sp_ = spell(midi, f)
            var v = valueOf(n.beats)
            var headW = sp * (v.type === 0 ? 1.69 : 1.18)
            var x = xOf(t, b) - headW / 2
            var y = yOf(sp_.pos)
            var st = n.state || "pending"
            layoutAccidental(c, acc, i, sp_, b, x, y)
            L.glyphs.push({ x: x, y: y, g: G.heads[v.type], ink: "note", index: i })
            for (var d = 0; d < v.dots; d++) {
                L.glyphs.push({ x: x + headW + sp * (0.35 + d * 0.5), y: yOf(sp_.pos % 2 === 0 ? sp_.pos + 1 : sp_.pos), g: G.dot, ink: "note", index: i })
            }
            layoutLedgers(c, sp_.pos, x, headW)
            L.marks.push({ x: x + headW / 2, y: sectionRow + sp * 1.0, index: i })
            // The technique sign under the state sign, above the chord symbols (1.31).
            if (n.technique) {
                L.techniques.push({ x: x + headW / 2, y: sectionRow + sp * 2.4, index: i, technique: String(n.technique) })
            }
            L.boxes[i] = { x: x, w: headW }
            var unit = bl[b].den === 8 && bl[b].num % 3 === 0 ? 1.5 : 1
            var spq = (bl[b].end - bl[b].time) / (bl[b].num * 4 / bl[b].den)
            items.push({ i: i, x: x, y: y, pos: sp_.pos, w: headW, v: v, bar: b, st: st, tied: !!n.tied,
                         group: Math.floor((t - bl[b].time) / spq / unit + 1e-3), t: t })
        }
        return items
    }
    /** The accidental in front of a note, if the key and the bar so far do not already say it. */
    function layoutAccidental(c, acc, i, sp_, b, x, y) {
        const sp = c.sp, ns = c.ns, bl = c.bl, L = c.L, G = c.G
        const f = bl[b].key
        var prevTied = i > 0 && ns[i - 1].tied && Number(ns[i - 1].midi) === Number(ns[i].midi)
        var key = sp_.pos
        var current = acc[key] !== undefined ? acc[key] : keyAlter(sp_.letter, f)
        if (sp_.alter !== current && !(prevTied && frame.barAt(barList, Number(ns[i - 1].time)) !== b)) {
            var ag = sp_.alter > 0 ? G.sharp : sp_.alter < 0 ? G.flat : G.natural
            var aw = sp_.alter > 0 ? 1.0 : sp_.alter < 0 ? 0.9 : 0.7
            L.glyphs.push({ x: x - sp * (aw + 0.25), y: y, g: ag, ink: "note", index: i })
        }
        acc[key] = sp_.alter
    }
    /** Ledger lines above and below the staff for a head at `pos`. */
    function layoutLedgers(c, pos, x, headW) {
        const sp = c.sp, L = c.L, ledgerT = c.ledgerT
        for (var p = -2; p >= pos; p -= 2) {
            L.rects.push({ x: x - sp * 0.4, y: yOf(p) - ledgerT / 2, w: headW + sp * 0.8, h: ledgerT, ink: "" })
        }
        for (var q = 10; q <= pos; q += 2) {
            L.rects.push({ x: x - sp * 0.4, y: yOf(q) - ledgerT / 2, w: headW + sp * 0.8, h: ledgerT, ink: "" })
        }
    }
    /** Stems, beams, flags and triplet signs. */
    function layoutBeams(c, items) {
        const rs = c.rs
        // A rest between two notes ends a beam.
        function restBetween(t0, t1) {
            for (var k = 0; rs && k < rs.length; k++) {
                var x = Number(rs[k].time)
                if (x > t0 + 1e-6 && x < t1 - 1e-6) return true
            }
            return false
        }
        var g = 0
        while (g < items.length) {
            var h = g
            if (items[g].v.type >= 3) {
                while (h + 1 < items.length && items[h + 1].v.type >= 3 && items[h + 1].bar === items[g].bar
                       && items[h + 1].group === items[g].group
                       && !restBetween(items[h].t, items[h + 1].t)) {
                    h++
                }
            }
            layoutGroup(c, items.slice(g, h + 1))
            g = h + 1
        }
    }
    /** Stem, flags and, for a group of more than one, the beams of grouped notes. */
    function layoutGroup(c, grp) {
        const sp = c.sp, L = c.L, G = c.G, stemW = c.stemW
        var avg = 0
        for (var a = 0; a < grp.length; a++) avg += grp[a].pos
        avg /= grp.length
        var up = avg < 4
        var sx = function (it) { return up ? it.x + it.w - stemW : it.x }
        var natural = function (it) {
            // 3.5 spaces, and at least to the middle line for notes on ledger lines.
            var mid = yOf(4)
            return up ? Math.min(it.y - sp * 3.5, mid) : Math.max(it.y + sp * 3.5, mid)
        }
        var beamAt = null
        if (grp.length > 1) {
            beamAt = layoutBeamLines(c, grp, up, sx, natural)
        }
        for (var z = 0; z < grp.length; z++) {
            var it = grp[z]
            if (it.v.type === 0) continue
            var end = beamAt ? beamAt(sx(it)) : natural(it)
            var attach = up ? it.y - sp * 0.168 : it.y + sp * 0.168
            L.rects.push({ x: sx(it), y: Math.min(end, attach), w: stemW, h: Math.abs(attach - end), ink: "" })
            if (!beamAt && it.v.type >= 3) {
                L.glyphs.push({ x: sx(it), y: end, g: (up ? G.flagsUp : G.flagsDown)[it.v.type], ink: "" })
            }
            if (!beamAt && it.v.triplet) {
                L.glyphs.push({ x: it.x, y: up ? end - sp * 0.8 : end + sp * 1.8, g: "", ink: "" })
            }
            it.up = up
        }
    }
    /** The beam bars of a group, one to three levels over the notes that have them. */
    function layoutBeamBars(c, grp, up, sx, beamAt) {
        for (var lv = 1; lv <= 3; lv++) {
            for (var u = 0; u < grp.length; u++) {
                if (grp[u].v.type < 2 + lv) continue
                var e = u
                while (e + 1 < grp.length && grp[e + 1].v.type >= 2 + lv) e++
                layoutBeamBar(c, grp, u, e, lv, up, sx, beamAt)
                u = e
            }
        }
    }
    /** One bar of a beam at level lv from note u to e; a lone note gets a stub. */
    function layoutBeamBar(c, grp, u, e, lv, up, sx, beamAt) {
        const sp = c.sp, L = c.L, stemW = c.stemW
        const thick = sp * 0.5, gap = sp * 0.25
        const off = (lv - 1) * (thick + gap) * (up ? 1 : -1)
        var xa = sx(grp[u]), xb = sx(grp[e]) + stemW
        if (e === u) {
            var stub = sp * 1.1
            if (u === grp.length - 1) { xa = sx(grp[u]) - stub; xb = sx(grp[u]) + stemW }
            else { xa = sx(grp[u]); xb = xa + stub }
        }
        var ya = beamAt(xa) + off, yb = beamAt(xb) + off
        var t2 = up ? thick : -thick
        L.polys.push({ pts: [xa, ya, xb, yb, xb, yb + t2, xa, ya + t2], ink: "" })
    }
    /** Beams and triplet sign of a group of notes; returns the beam line as function of x. */
    function layoutBeamLines(c, grp, up, sx, natural) {
        const sp = c.sp, L = c.L, stemW = c.stemW
        var beamAt
        var x0 = sx(grp[0]), x1 = sx(grp[grp.length - 1])
        var b0 = natural(grp[0]), b1 = natural(grp[grp.length - 1])
        var dy = Math.max(-sp, Math.min(sp, b1 - b0))
        var slope = x1 > x0 ? dy / (x1 - x0) : 0
        var shift = 0
        for (var m = 0; m < grp.length; m++) {
            var by = b0 + slope * (sx(grp[m]) - x0)
            var need = up ? by - (grp[m].y - sp * 2.5) : (grp[m].y + sp * 2.5) - by
            shift = Math.max(shift, need)
        }
        b0 += up ? -shift : shift
        beamAt = function (x) { return b0 + slope * (x - x0) }
        layoutBeamBars(c, grp, up, sx, beamAt)
        var allTriplets = grp.every(function (it) { return it.v.triplet })
        if (allTriplets) {
            var cx = (x0 + x1) / 2
            var cy = beamAt(cx) + (up ? -sp * 1.2 : sp * 2.0)
            L.glyphs.push({ x: cx - sp * 0.5, y: cy, g: "", ink: "" })
        }
        return beamAt
    }
    /** Ties: to the next note, on the side away from the stem; to the line end across lines. */
    function layoutTies(c, items) {
        const first = c.first, per = c.per, sp = c.sp, bl = c.bl, L = c.L
        for (var y2 = 0; y2 < items.length; y2++) {
            var a1 = items[y2]
            if (!a1.tied) continue
            var nxt = y2 + 1 < items.length && items[y2 + 1].i === a1.i + 1 ? items[y2 + 1] : null
            var tx0 = a1.x + a1.w + sp * 0.1
            var tx1 = nxt ? nxt.x - sp * 0.1 : headerWidth + Math.min(per, bl.length - first) * barWidth - sp * 0.3
            var below = a1.up !== false
            var ty = a1.y + (below ? sp * 0.45 : -sp * 0.45)
            var hgt = Math.min(sp * 1.2, Math.max(sp * 0.5, (tx1 - tx0) * 0.12)) * (below ? 1 : -1)
            var th = sp * 0.36 * (below ? 1 : -1)
            var dx = (tx1 - tx0) / 3
            L.ties.push({ ink: "note", index: a1.i, path: "M " + tx0 + " " + ty
                + " C " + (tx0 + dx) + " " + (ty + hgt) + " " + (tx1 - dx) + " " + (ty + hgt) + " " + tx1 + " " + ty
                + " C " + (tx1 - dx) + " " + (ty + hgt - th) + " " + (tx0 + dx) + " " + (ty + hgt - th) + " " + tx0 + " " + ty + " Z" })
        }
    }

    /** Colour of a layout part; "note" parts follow the live state of note `index`. */
    function inkColor(ink, index, revision) {
        if (ink === "note") {
            var st = shownState(index, revision)
            return st === "pending" || marks !== KanteBassStaff.Marks.Full ? KanteStyle.textColor : KanteStyle.noteStateColor(st)
        }
        if (ink === "line") return KanteStyle.mutedTextColor
        if (ink === "chord") return KanteStyle.strongTextColor
        if (ink === "muted") return KanteStyle.mutedTextColor
        if (ink === "" || ink === "pending" || ink === undefined) return KanteStyle.textColor
        return KanteStyle.noteStateColor(ink)
    }

    // Rehearsal marks (1.50); the probe measures the row.
    KanteRehearsalMark { id: markProbe; visible: false; text: "A"; pixelSize: staff.sp * 1.4; Accessible.ignored: true }

    // The lines shown, each with its notation (see KanteStaffLines).
    KanteStaffLines {
        id: lineView
        owner: staff
        room: frame
        unit: staff.sp
        delegate: KanteStaffLines.Line {
            id: line
            view: lineView

            // Rehearsal marks (1.50); the probe measures the row.
            Repeater {
                model: line.lay.sections
                delegate: KanteRehearsalMark {
                    required property var modelData
                    x: modelData.x
                    y: Math.round((staff.sectionRow - height) / 2)
                    text: modelData.text
                    pixelSize: staff.sp * 1.4
                    maximumWidth: modelData.maxW
                    Accessible.ignored: true
                }
            }

            // Loop range (1.35), as high as the cursor, behind the staff.
            Repeater {
                model: line.loops
                delegate: KanteLoopBracket {
                    required property var modelData
                    x: modelData.x
                    y: staff.staffTop - staff.sp * 1.5
                    width: modelData.w
                    height: staff.sp * 7
                    atStart: modelData.left
                    atEnd: modelData.right
                }
            }

            // Selection band behind the current note.
            Rectangle {
                readonly property var box: staff.currentIndex >= 0 ? line.lay.boxes[staff.currentIndex] : undefined
                visible: box !== undefined
                x: visible ? box.x - staff.sp * 0.6 : 0
                y: visible ? staff.staffTop - staff.sp * 1.5 : 0
                width: visible ? box.w + staff.sp * 1.2 : 0
                height: staff.sp * 7
                color: KanteStyle.selectionColor
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: KanteStyle.focusColor }
            }

            Repeater {
                model: line.lay.rects
                delegate: Rectangle {
                    required property var modelData
                    x: modelData.x
                    y: modelData.y
                    width: modelData.w
                    height: modelData.h
                    color: staff.inkColor(modelData.ink)
                    opacity: modelData.ink === "line" ? 0.8 : 1
                }
            }
            Repeater {
                model: line.lay.polys
                delegate: Shape {
                    required property var modelData
                    antialiasing: true
                    ShapePath {
                        strokeColor: "transparent"
                        fillColor: staff.inkColor(modelData.ink)
                        PathPolyline {
                            path: {
                                var p = modelData.pts
                                return [Qt.point(p[0], p[1]), Qt.point(p[2], p[3]), Qt.point(p[4], p[5]), Qt.point(p[6], p[7]), Qt.point(p[0], p[1])]
                            }
                        }
                    }
                }
            }
            Repeater {
                model: line.lay.ties
                delegate: Shape {
                    required property var modelData
                    antialiasing: true
                    ShapePath {
                        strokeColor: "transparent"
                        fillColor: staff.inkColor(modelData.ink, modelData.index, staff.stateRevision)
                        PathSvg { path: modelData.path }
                    }
                }
            }
            Repeater {
                model: line.lay.glyphs
                delegate: KanteText {
                    required property var modelData
                    readonly property bool glyph: modelData.g !== ""
                    readonly property bool current: modelData.index !== undefined && modelData.index === staff.currentIndex
                    x: modelData.x
                    y: modelData.y - (glyph ? baselineOffset : 0)
                    text: glyph ? modelData.g : modelData.text
                    color: {
                        var c = staff.inkColor(modelData.ink, modelData.index, staff.stateRevision)
                        return current && modelData.ink === "note" && staff.shownState(modelData.index, staff.stateRevision) === "pending" ? KanteStyle.strongTextColor : c
                    }
                    readonly property bool chord: modelData.chord === true
                    font.family: glyph ? music.font.family : chord ? KanteStyle.defaultFont.family : KanteStyle.monoFont(10, false).family
                    font.pixelSize: glyph ? Math.round(staff.sp * 4) : chord ? Math.max(10, Math.round(staff.sp * 1.6)) : Math.max(8, Math.round(staff.sp * 0.95))
                    font.weight: chord ? Font.DemiBold : Font.Normal
                    Accessible.ignored: true
                }
            }
            // A mark is built once its note has a state to show (1.81); built by a state change on a
            // live line it moves (A4), built with the line it stays still.
            Repeater {
                model: line.lay.marks
                delegate: Item {
                    id: markSlot
                    required property var modelData
                    readonly property bool full: staff.marks === KanteBassStaff.Marks.Full
                    readonly property string st: staff.shownState(modelData.index, staff.stateRevision)
                    property bool live: false
                    Component.onCompleted: live = true
                    width: Math.round(staff.sp * (full ? 1.3 : 0.95))
                    height: width
                    x: modelData.x - width / 2
                    y: modelData.y - height / 2
                    Loader {
                        anchors.fill: parent
                        active: markSlot.st !== "pending"
                        onLoaded: {
                            if (markSlot.live && !staff.calm) {
                                item.play()
                            }
                        }
                        sourceComponent: KanteNoteMark {
                            visible: drawn
                            noteState: markSlot.st
                            cents: staff.stateRevision >= 0 ? staff.centsOf(markSlot.modelData.index) : NaN
                            showCents: staff.showCents && markSlot.full
                            color: markSlot.full ? KanteStyle.noteStateColor(noteState) : KanteStyle.mutedTextColor
                        }
                    }
                }
            }

            Repeater {
                model: line.lay.techniques
                delegate: KanteTechniqueMark {
                    required property var modelData
                    technique: modelData.technique
                    result: noteState.shownTechniqueResult(modelData.index, staff.stateRevision)
                    color: staff.marks === KanteBassStaff.Marks.Quiet ? KanteStyle.mutedTextColor : resultColor
                    height: Math.round(staff.sp * 1.2)
                    width: implicitWidth
                    x: modelData.x - width / 2
                    y: modelData.y - height / 2
                }
            }

            Rectangle {
                readonly property int bar: staff.currentBar
                visible: line.holdsBar && staff.cursor
                x: visible ? Math.round(staff.xOf(staff.position, bar)) : 0
                y: staff.staffTop - staff.sp * 1.5
                width: Math.max(2, KanteStyle.unit(2))
                height: staff.sp * 7
                color: KanteStyle.accentColor
                opacity: 0.8
            }
        }
    }

}
