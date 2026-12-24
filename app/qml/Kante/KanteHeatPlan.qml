import QtQuick
import "."

/**
 * What KanteHeatGrid draws (Kante 1.87): fill, frame, plate and number of every cell in view, in
 * one Canvas, without input, labels or focus. The grid hands on itself, the cells' area, their
 * places, texts and looks, and asks for a repaint (requestPaint) when one of them changes.
 *
 *   canvas (the view) ─ origin: `area` in the canvas ─► cell (r, c) at origin + (xOf(c), yOf(r))
 */
Canvas {
    id: plan

    required property Item source
    /** Where the cells stand; it moves under the canvas when they scroll. */
    required property Item area
    /** x of a column and y of a row in `area`. */
    required property var xOf
    required property var yOf
    /** Text of every cell, by row and column. */
    required property var texts
    /** Look of each level by level + 1 (so no data is 0). */
    required property var looks
    required property FontMetrics metrics

    onPaint: _paintCells(getContext("2d"), area.mapToItem(plan, 0, 0))

    /** A font as the canvas takes it. */
    function _font(f) {
        const size = f.pixelSize > 0 ? f.pixelSize + "px" : f.pointSize + "pt"
        return (f.bold ? "bold " : "") + size + " \"" + f.family + "\""
    }
    /** Draws the cells in view; `origin` is where the first cell stands in the canvas. */
    function _paintCells(ctx, origin) {
        ctx.reset()
        ctx.font = _font(source.valueFont)
        ctx.textAlign = "center"
        ctx.textBaseline = "alphabetic"
        for (let r = 0; r < source.rowCount; r++) {
            const y = origin.y + yOf(r)
            if (y + source.cellSide < 0 || y > height) {
                continue
            }
            for (let c = 0; c < source.columnCount; c++) {
                const x = origin.x + xOf(c)
                if (x + source.cellWidth >= 0 && x <= width) {
                    _paintCell(ctx, x, y, r, c)
                }
            }
        }
    }
    /** One cell: fill, frame, then the number on its plate. */
    function _paintCell(ctx, x, y, r, c) {
        if (!source.showEmpty && source.isEmpty(r, c)) {
            return
        }
        const level = source.levelAt(r, c)
        const look = looks[level + 1]
        const w = source.cellWidth
        const h = source.cellSide
        // A frame lies inside the edge and the fill inside the frame, as a Rectangle's border.
        const b = look.framed ? KanteStyle.borderWidth : 0
        if (level >= 0) {
            ctx.fillStyle = look.color
            ctx.fillRect(x + b, y + b, w - 2 * b, h - 2 * b)
        }
        if (look.framed) {
            ctx.strokeStyle = KanteStyle.frameColor
            ctx.lineWidth = b
            ctx.strokeRect(x + b / 2, y + b / 2, w - b, h - b)
        }
        const text = texts[r][c]
        if (!source.showValues || text === "") {
            return
        }
        const top = y + (h - metrics.height) / 2
        if (look.plate) {
            const plateWidth = Math.ceil(metrics.advanceWidth(text)) + KanteStyle.unit(4)
            ctx.fillStyle = KanteStyle.backgroundColor
            ctx.fillRect(x + (w - plateWidth) / 2, top, plateWidth, metrics.height)
        }
        ctx.fillStyle = look.ink
        ctx.fillText(text, x + w / 2, top + metrics.ascent)
    }
}
