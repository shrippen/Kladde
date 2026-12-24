pragma Singleton
import QtQuick
import "."

/**
 * The outline of Kante's cut surfaces, one place for every component that draws one.
 * `KanteStyle.corners` picks how they end:
 *
 *   Cut       ──────╲        Stepped       ┌───    two steps of KanteStyle.cornerStep on
 *             │      │                   ┌─┘       every corner (one on a low surface)
 *             ╲──────┘                 ┌─┘
 *
 * A surface without a cut (depth 0) is square in both.
 */
QtObject {
    /** Which corners of a surface step: all four, or the upper two (tabs). */
    enum Stepped {
        All,
        Upper
    }

    // Lower surfaces take one step (px at a grid unit of 18).
    readonly property int twoStepsFrom: 32

    function stepped(cutTopRight, cutBottomLeft) {
        return KanteStyle.corners === KanteStyle.Corners.Stepped && (cutTopRight > 0 || cutBottomLeft > 0)
    }

    function _steps(h) {
        return h < KanteStyle.unit(twoStepsFrom) ? 1 : 2
    }

    // Small items shrink the step, so opposite stairs never cross.
    function _step(w, h) {
        return Math.max(0, Math.min(KanteStyle.cornerStep, Math.floor(Math.min(w, h) / 4)))
    }

    /** How far a stair reaches along each edge, to keep bars and lines inside; 0 if not stepped. */
    function reach(w, h, cut) {
        return stepped(cut, 0) ? _steps(h) * _step(w, h) : 0
    }

    /** Closed outline of a `w` x `h` surface, `inset` px in, for a PathPolyline. */
    function points(w, h, inset, cutTopRight, cutBottomLeft, sides) {
        const near = inset
        if (!stepped(cutTopRight, cutBottomLeft)) {
            const right = w - inset, bottom = h - inset
            return [Qt.point(near, near), Qt.point(right - cutTopRight, near), Qt.point(right, near + cutTopRight),
                    Qt.point(right, bottom), Qt.point(near + cutBottomLeft, bottom),
                    Qt.point(near, bottom - cutBottomLeft), Qt.point(near, near)]
        }

        // Whole pixels: a stair on a fraction blurs.
        const right = Math.round(w) - inset, bottom = Math.round(h) - inset
        const stair = _stair(_steps(h), _step(w, h))
        const back = stair.slice().reverse()
        const low = sides === KanteOutline.Stepped.Upper ? [Qt.point(0, 0)] : null
        const list = stair.map(p => Qt.point(near + p.x, near + p.y))
            .concat(back.map(p => Qt.point(right - p.x, near + p.y)))
            .concat((low || stair).map(p => Qt.point(right - p.x, bottom - p.y)))
            .concat((low || back).map(p => Qt.point(near + p.x, bottom - p.y)))
        list.push(list[0])
        return list
    }

    // One corner, from its side edge to its top edge: (0,2s) (s,2s) (s,s) (2s,s) (2s,0).
    function _stair(steps, s) {
        const list = [Qt.point(0, steps * s)]
        for (let i = 1; i <= steps; i++) {
            list.push(Qt.point(i * s, (steps - i + 1) * s))
            list.push(Qt.point(i * s, (steps - i) * s))
        }
        return list
    }

    /** The part of a stepped outline `inset` px in that lies `width` px from `x` on (both measured
     *  inside the inset), in the part's own coordinates: a segment's fill within a frame. */
    function slice(w, h, inset, cut, x, width) {
        const from = inset + x
        return points(w, h, inset, cut, 0, KanteOutline.Stepped.All)
            .map(p => Qt.point(Math.max(0, Math.min(width, p.x - from)), p.y - inset))
    }

    /**
     * A card's accent bar. Stepped: the top `barHeight` px of its outline. Cut: along the top and
     * on down the slant, equally thick; without a cut it ends with the card.
     *
     *   ━━━━━━━╲
     *            ╲
     */
    function bar(w, h, barHeight, cutTopRight, cutBottomLeft) {
        if (stepped(cutTopRight, cutBottomLeft)) {
            return points(w, h, 0, cutTopRight, cutBottomLeft, KanteOutline.Stepped.All)
                .map(p => Qt.point(p.x, Math.min(p.y, barHeight)))
        }
        if (cutTopRight <= 0) {
            return [Qt.point(0, 0), Qt.point(w, 0), Qt.point(w, barHeight), Qt.point(0, barHeight), Qt.point(0, 0)]
        }

        // Measured along the edges, a slant of 45° makes the bar's thickness longer by √2.
        return [Qt.point(0, 0), Qt.point(w - cutTopRight, 0), Qt.point(w, cutTopRight),
                Qt.point(w, cutTopRight + barHeight * Math.SQRT2),
                Qt.point(w - cutTopRight - barHeight * (Math.SQRT2 - 1), barHeight),
                Qt.point(0, barHeight), Qt.point(0, 0)]
    }
}
