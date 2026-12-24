import QtQuick

/**
 * What the note views (KanteTabLane, KanteKeyLane and, through KanteStaffFrame,
 * KanteTabStaff and KanteBassStaff) ask of bars and parts (Kante 1.87). Has no look of
 * its own.
 *
 *   bars    timeOf() a bar's start (a number or {time, number}), labelOf() its number,
 *           lastAtOrBefore() the entry at a time
 *   parts   partAt() the part in effect at a bar: its own section or the one before;
 *           marks() the rehearsal marks by bar; partOf() the part of bar i, "" for none
 */
QtObject {
    /** Start of a bar in seconds: 3 or {time: 3}. */
    function timeOf(b) {
        return typeof b === "object" && b !== null ? Number(b.time) : Number(b)
    }
    /** Label of a bar (1.28): its `number` as sent (written bar number), else index + 1. */
    function labelOf(o, i) {
        const n = typeof o === "object" && o !== null ? o.number : undefined
        return n === undefined || n === null || String(n) === "" ? String(i + 1) : String(n)
    }
    /** Index of the last entry of `list` (sorted by time) at or before time t; -1 before the first. */
    function lastAtOrBefore(list, t) {
        let a = 0
        let b = list ? list.length : 0
        while (a < b) {
            const m = (a + b) >> 1
            if (timeOf(list[m]) <= t + 1e-6) {
                a = m + 1
            } else {
                b = m
            }
        }
        return a - 1
    }
    /** The part at bar i (1.50): `text`, its own section, else the part of `list[i - 1]`. */
    function partAt(list, i, text) {
        if (text !== "") {
            return text
        }
        return i > 0 ? list[i - 1].part : ""
    }
    /** The part of entry i of a list with `part`; "" for no entry. */
    function partOf(list, i) {
        return i >= 0 && list[i] ? list[i].part : ""
    }
    /**
     * Rehearsal marks by bar (1.50): [{text, next, part}]; next the time of the next bar with
     * a mark, part the mark in effect.
     */
    function marks(bars) {
        const out = []
        for (let i = 0; bars && i < bars.length; i++) {
            const o = bars[i]
            const text = typeof o === "object" && o !== null ? KanteStyle.rehearsalText(o.section) : ""
            out.push({ text: text, next: Infinity, part: partAt(out, i, text) })
        }

        let next = Infinity
        for (let i = out.length - 1; i >= 0; i--) {
            out[i].next = next
            if (out[i].text !== "") {
                next = timeOf(bars[i])
            }
        }
        return out
    }
}
