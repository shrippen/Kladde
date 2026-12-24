import QtQuick
import "."

/**
 * What a cell of KanteHeatGrid holds, says and looks like: its value and level, its texts and
 * names, the legend's entries and the colours per level. Draws nothing and keeps no state: every
 * function takes the grid `g` and reads its properties, so a binding that calls one follows them.
 *
 *   cells[r][c] ─► numberOf ─► levelOf (0..4, -1 no data) ─► looksOf (colour, ink, frame)
 *                     └──────► textOf ─► nameOf, tipOf
 */
QtObject {
    /** Entry of a cell as given: a number, null or an object. */
    function entryOf(g, r, c) {
        const row = g.cells[r]
        return row && c < row.length ? row[c] : null
    }
    /** Value of a cell; NaN without data. */
    function numberOf(g, r, c) {
        const e = entryOf(g, r, c)
        if (e === null || e === undefined) {
            return NaN
        }
        const v = typeof e === "object" ? e.value : e
        return v === null || v === undefined || v === "" ? NaN : Number(v)
    }
    function hasLabel(g, r, c) {
        const e = entryOf(g, r, c)
        return !!e && typeof e === "object" && e.label !== undefined && e.label !== null
    }
    /** A cell without a value and without a label. */
    function isEmpty(g, r, c) {
        return isNaN(numberOf(g, r, c)) && !hasLabel(g, r, c)
    }
    function columnCountOf(g) {
        let n = g.columnLabels.length
        for (let r = 0; r < g.cells.length; r++) {
            n = Math.max(n, g.cells[r] ? g.cells[r].length : 0)
        }
        return n
    }
    /** Lowest and highest value of the cells, [0, 1] without any. */
    function rangeOf(g) {
        let lo = Infinity
        let hi = -Infinity
        for (let r = 0; r < g.cells.length; r++) {
            for (let c = 0; g.cells[r] && c < g.cells[r].length; c++) {
                const v = numberOf(g, r, c)
                if (!isNaN(v)) {
                    lo = Math.min(lo, v)
                    hi = Math.max(hi, v)
                }
            }
        }
        return lo <= hi ? [lo, hi] : [0, 1]
    }
    function anyEmpty(g) {
        for (let r = 0; r < g.rowCount; r++) {
            for (let c = 0; c < g.columnCount; c++) {
                if (isEmpty(g, r, c)) {
                    return true
                }
            }
        }
        return false
    }
    function anyData(g) {
        for (let r = 0; r < g.rowCount; r++) {
            for (let c = 0; c < g.columnCount; c++) {
                if (!isEmpty(g, r, c)) {
                    return true
                }
            }
        }
        return false
    }

    /** A value as the cells and the legend show it. */
    function format(g, v) {
        if (typeof g.formatter === "function") {
            return String(g.formatter(v))
        }
        return KanteAxisMath.numberText(Math.round(v * 10) / 10, g.locale) + g.unit
    }
    /** Text in a cell: its label, the formatted value or `emptyText`. */
    function textOf(g, r, c) {
        if (hasLabel(g, r, c)) {
            return String(entryOf(g, r, c).label)
        }
        const v = numberOf(g, r, c)
        return isNaN(v) ? g.emptyText : format(g, v)
    }
    /** The text of every cell, by row and column. */
    function textsOf(g) {
        const out = []
        for (let r = 0; r < g.rowCount; r++) {
            const row = []
            for (let c = 0; c < g.columnCount; c++) {
                row.push(textOf(g, r, c))
            }
            out.push(row)
        }
        return out
    }
    /** Level 0 to 4 of a value on the scale, -1 for no data. */
    function levelOf(g, v) {
        if (isNaN(v)) {
            return -1
        }
        const span = g.scaleMax - g.scaleMin
        if (span <= 0) {
            return 0
        }
        return Math.max(0, Math.min(4, Math.round((v - g.scaleMin) / span * 4)))
    }

    /** Entry i of `names`, else of `labels`, else "" (no invented index: a gap stays a gap). */
    function pick(names, labels, i) {
        if (names && i < names.length && String(names[i]) !== "") {
            return String(names[i])
        }
        return labels && i < labels.length ? String(labels[i]) : ""
    }
    function rowName(g, r) {
        return pick(g.rowNames, g.rowLabels, r)
    }
    function columnName(g, c) {
        return pick(g.columnNames, g.columnLabels, c)
    }
    /** What a screen reader says for a cell, its row's name given so a whole row asks once. */
    function nameOf(g, r, c, row) {
        const e = entryOf(g, r, c)
        if (e && typeof e === "object" && e.accessibleName) {
            return String(e.accessibleName)
        }
        // "G, 3: 80 %"; without a name the part is left out: "G: 80 %", "80 %".
        const column = columnName(g, c)
        const where = row !== "" && column !== "" ? row + ", " + column : row + column
        // A blank cell (label "") still says its value: the word of its level, else the number.
        let what = textOf(g, r, c)
        const v = numberOf(g, r, c)
        if (what === "" && !isNaN(v)) {
            const word = g.legendLabels && g.legendLabels[levelOf(g, v)]
            what = word ? String(word) : format(g, v)
        }
        if (what === "") {
            return where
        }
        return where !== "" ? where + ": " + what : what
    }
    /** The cell's `tip`, else its name. */
    function tipOf(g, r, c) {
        const e = entryOf(g, r, c)
        return e && typeof e === "object" && e.tip ? String(e.tip) : nameOf(g, r, c, rowName(g, r))
    }
    /** What a screen reader says for a row: its cells' names, gaps left out. */
    function rowSummary(g, r) {
        const names = []
        const row = rowName(g, r)
        for (let c = 0; c < g.columnCount; c++) {
            if (g.showEmpty || !isEmpty(g, r, c)) {
                names.push(nameOf(g, r, c, row))
            }
        }
        return names.join("; ")
    }

    /** Text of the legend key of level k: `legendLabels[k]` or the value at level k. */
    function legendText(g, k) {
        const labels = g.legendLabels
        if (labels && k < labels.length && labels[k] !== undefined && labels[k] !== null) {
            return String(labels[k])
        }
        return format(g, g.scaleMin + (g.scaleMax - g.scaleMin) * k / 4)
    }
    /** The legend's entries as KanteLegend takes them ({color, text}). */
    function legendOf(g) {
        const out = []
        // A flat scale (all values alike) has one level, 0.
        const levels = g.flat ? [0] : g.legendLevels
        for (let i = 0; i < levels.length; i++) {
            const k = Math.max(0, Math.min(4, levels[i]))
            out.push({ color: KanteStyle.levelColor(k, 4), text: legendText(g, k) })
        }
        // No data: a framed key like the framed cell, or a blank one like the gap.
        if (g.hasEmpty && g.noDataText !== "") {
            out.push(g.showEmpty ? { color: "transparent", text: g.emptyText + " " + g.noDataText, frame: true }
                                 : { color: "transparent", text: g.noDataText, frame: false })
        }
        return out
    }

    /** `top` over `base` by its alpha, opaque. */
    function over(top, base) {
        const a = top.a
        return Qt.rgba(top.r * a + base.r * (1 - a), top.g * a + base.g * (1 - a), top.b * a + base.b * (1 - a), 1)
    }
    /** Fill of a level as drawn on the page ground (opaque); -1 (no data) is the ground. */
    function fillOf(level) {
        const ground = over(KanteStyle.backgroundColor, KanteStyle.backgroundColor)
        if (level < 0) {
            return ground
        }
        return over(KanteStyle.levelColor(level, 4), ground)
    }
    /**
     * Text colour on a fill: the ground, the strong text or the text on a state colour,
     * whichever reads best (the middle of the cyan scale needs the darkest of them).
     */
    function inkOf(fill) {
        const inks = [KanteStyle.backgroundColor, KanteStyle.strongTextColor, KanteStyle.onStateColor]
        let best = inks[0]
        for (let i = 1; i < inks.length; i++) {
            if (KanteStyle.contrastOf(over(inks[i], fill), fill) > KanteStyle.contrastOf(over(best, fill), fill)) {
                best = inks[i]
            }
        }
        return best
    }
    /** Inner line of the focus ring on a level: the ground or the strong text, whichever stands out on the fill. */
    function ringInnerOf(level) {
        return KanteStyle.inkOn(fillOf(level))
    }
    /**
     * What each level looks like, by level + 1 (so no data is 0): fill, frame, plate, the
     * number's colour and the inner line of the focus ring.
     */
    function looksOf(g) {
        const out = []
        for (let level = -1; level <= 4; level++) {
            const fill = fillOf(level)
            const ink = inkOf(fill)
            const plate = level >= 0 && KanteStyle.contrastOf(over(ink, fill), fill) < g.minContrast
            out.push({
                color: level < 0 ? "transparent" : KanteStyle.levelColor(level, 4),
                framed: level <= 0,
                plate: plate,
                ink: level < 0 ? KanteStyle.mutedTextColor : plate ? KanteStyle.strongTextColor : ink,
                ringInner: ringInnerOf(level)
            })
        }
        return out
    }
}
