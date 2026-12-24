import QtQuick
import "."

/**
 * How large the cells and labels of KanteHeatGrid are, where a cell stands and where the focus
 * goes. Draws nothing and keeps no state: every function takes the grid `g` and reads its
 * properties, so a binding that calls one follows them.
 *
 *          x = column × (cellWidth + spacing), mirrored right to left
 *          y = row × (cellSide + spacing)
 */
QtObject {
    /** Cells as wide as the widest text (and the widest column label lying flat). */
    function cellWidthOf(g, valueMetrics, labelMetrics) {
        let w = g.cellSize
        for (let r = 0; g.showValues && r < g.rowCount; r++) {
            for (let c = 0; c < g.columnCount; c++) {
                w = Math.max(w, valueMetrics.advanceWidth(g.textOf(r, c)) + KanteStyle.unit(8))
            }
        }
        if (g.columnLabelsVertical) {
            w = Math.max(w, labelMetrics.height + KanteStyle.unit(4))
        } else {
            for (const label of g.columnLabels.concat(g.reserveColumnLabels)) {
                w = Math.max(w, labelMetrics.advanceWidth(String(label)) + KanteStyle.unit(4))
            }
        }
        return Math.ceil(w)
    }
    /** Row labels as wide as the widest label (and the row title, measured by `title`). */
    function labelWidthOf(g, title, metrics) {
        // The title as drawn (capitals and letter spacing of the label font), not its bare advance.
        let w = g.rowTitle !== "" ? title.implicitWidth : 0
        // Measured anew when the row label font changes.
        void metrics.font
        for (const label of g.rowLabels.concat(g.reserveRowLabels)) {
            w = Math.max(w, metrics.advanceWidth(String(label)))
        }
        return Math.ceil(w)
    }
    /** Length of an upright column label: the longest, at most `columnLabelMaxLength`. */
    function labelLengthOf(g, metrics) {
        let w = 0
        for (const label of g.columnLabels.concat(g.reserveColumnLabels)) {
            w = Math.max(w, metrics.advanceWidth(String(label)))
        }
        w = Math.ceil(w) + 1
        return g.columnLabelMaxLength > 0 ? Math.min(w, g.columnLabelMaxLength) : w
    }
    /** The legend on one line, so an unsized grid is wide enough for it. */
    function legendWidthOf(g, title, metrics) {
        let w = g.legendTitle !== "" ? title.implicitWidth + KanteStyle.unit(12) : 0
        for (let i = 0; i < g.legendModel.length; i++) {
            w += KanteStyle.swatchSize + KanteStyle.unit(6) + metrics.advanceWidth(g.legendModel[i].text) + KanteStyle.unit(12)
        }
        return Math.ceil(w)
    }

    /** x of column c in the cells' area. */
    function xOf(g, c, mirrored) {
        return (mirrored ? g.columnCount - 1 - c : c) * (g.cellWidth + g.spacing)
    }
    function yOf(g, r) {
        return r * (g.cellSide + g.spacing)
    }
    /** Row at y in the cells' area, -1 between and beyond the rows. */
    function rowAt(g, y) {
        const side = g.cellSide + g.spacing
        const r = Math.floor(y / side)
        return r >= 0 && r < g.rowCount && y - r * side < g.cellSide ? r : -1
    }
    function columnAt(g, x, mirrored) {
        const side = g.cellWidth + g.spacing
        const k = Math.floor(x / side)
        if (k < 0 || k >= g.columnCount || x - k * side >= g.cellWidth) {
            return -1
        }
        return mirrored ? g.columnCount - 1 - k : k
    }

    /** A cell the focus can go to: inside the grid, and drawn. */
    function focusable(g, r, c) {
        return r >= 0 && r < g.rowCount && c >= 0 && c < g.columnCount && (g.showEmpty || !g.isEmpty(r, c))
    }
    /** The next focusable cell from (r, c) by (dr, dc) as [row, column]; null up to the edge. */
    function nextOf(g, r, c, dr, dc) {
        for (let rr = r + dr, cc = c + dc; rr >= 0 && rr < g.rowCount && cc >= 0 && cc < g.columnCount; rr += dr, cc += dc) {
            if (focusable(g, rr, cc)) {
                return [rr, cc]
            }
        }
        return null
    }
    /** First (`last`: last) focusable cell of row r, or of the grid for r < 0, as [row, column]; null if none. */
    function endOf(g, r, last) {
        const n = g.rowCount * g.columnCount
        for (let i = 0; i < n; i++) {
            const k = last ? n - 1 - i : i
            const rr = Math.floor(k / g.columnCount)
            const cc = k % g.columnCount
            if ((r < 0 || rr === r) && focusable(g, rr, cc)) {
                return [rr, cc]
            }
        }
        return null
    }
    /**
     * Where a key leads from the current cell, as [row, column]; null if nowhere, undefined for a
     * key that does not move. `ahead` is the column step of Right (-1 right to left).
     */
    function keyTarget(g, key, modifiers, ahead) {
        const row = g.currentRow
        const column = g.currentColumn
        if (key === Qt.Key_Left) {
            return nextOf(g, row, column, 0, -ahead)
        }
        if (key === Qt.Key_Right) {
            return nextOf(g, row, column, 0, ahead)
        }
        if (key === Qt.Key_Up) {
            return nextOf(g, row, column, -1, 0)
        }
        if (key === Qt.Key_Down) {
            return nextOf(g, row, column, 1, 0)
        }
        if (key === Qt.Key_Home || key === Qt.Key_End) {
            return endOf(g, modifiers & Qt.ControlModifier ? -1 : row, key === Qt.Key_End)
        }
        return undefined
    }
    /**
     * The focusable cell nearest to (r, c) as [row, column], null if none: (r, c) itself, else
     * the nearest in the same row, else in the same column, else the nearest by rows plus
     * columns. Of two alike, the one further on (right, below) first.
     */
    function nearestOf(g, r, c) {
        if (focusable(g, r, c)) {
            return [r, c]
        }
        for (let d = 1; d < g.columnCount; d++) {
            if (focusable(g, r, c + d)) {
                return [r, c + d]
            }
            if (focusable(g, r, c - d)) {
                return [r, c - d]
            }
        }
        for (let d = 1; d < g.rowCount; d++) {
            if (focusable(g, r + d, c)) {
                return [r + d, c]
            }
            if (focusable(g, r - d, c)) {
                return [r - d, c]
            }
        }
        // Backwards, so that of two alike the one further on (below, right) wins.
        let best = null
        let bestDistance = Infinity
        for (let rr = g.rowCount - 1; rr >= 0; rr--) {
            for (let cc = g.columnCount - 1; cc >= 0; cc--) {
                const distance = Math.abs(rr - r) + Math.abs(cc - c)
                if (distance < bestDistance && focusable(g, rr, cc)) {
                    best = [rr, cc]
                    bestDistance = distance
                }
            }
        }
        return best
    }
}
