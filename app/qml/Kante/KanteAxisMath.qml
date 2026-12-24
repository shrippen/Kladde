pragma Singleton
import QtQuick

/**
 * The arithmetic of axes, without a look: round steps, the decimals a label needs, ends and
 * ticks, a number with the language's decimal point. The charts, the scale bar, the heat grid,
 * the curve editor and `KanteStyle.niceStep` use it.
 *
 *   data 0.3 … 9.2, 4 ticks
 *   niceStep(2.2) -> 2.5   axis -> 0 … 10   ticks -> 0, 2.5, 5, 7.5, 10   decimalsOf(2.5) -> 1
 *   numberText(2.5, locale) -> "2,5", in English "2.5"
 */
QtObject {
    id: math

    readonly property int maxDecimals: 6
    /** Rounding remainder that still counts as none (0.3 / 0.1 is 2.9999…). */
    readonly property real tolerance: 1e-9
    /** The scatter chart's: a step up to this needs no decimals. */
    readonly property real coarseTolerance: 1e-6
    /** Steps of an axis in hours: ¼, ½, 1, … a day, two days, a week. */
    readonly property var hourSteps: [0.25, 0.5, 1, 2, 4, 6, 8, 12, 24, 48, 168]
    /** Most ticks one axis takes. */
    readonly property int maxTicks: 100

    /**
     * 1, 2, 2.5, 5 or 10 times a power of ten, at least `raw`
     * (0.7 -> 1, 2.2 -> 2.5, 31 -> 50). 1 when `raw` is not above 0.
     */
    function niceStep(raw) {
        if (!(raw > 0)) {
            return 1
        }
        const p10 = powerOf(raw)
        const f = raw / p10
        return (f <= 1 ? 1 : f <= 2 ? 2 : f <= 2.5 ? 2.5 : f <= 5 ? 5 : 10) * p10
    }
    /** 1-2-2.5-5 step at most `raw`. */
    function niceStepBelow(raw) {
        const p10 = powerOf(raw)
        const f = raw / p10
        return (f >= 5 ? 5 : f >= 2.5 ? 2.5 : f >= 2 ? 2 : 1) * p10
    }
    /** 1-2-5 step of whole numbers, at least `raw` and 1: for counts. */
    function wholeStep(raw) {
        const p10 = powerOf(raw)
        const f = raw / p10
        return Math.max(1, (f <= 1 ? 1 : f <= 2 ? 2 : f <= 5 ? 5 : 10) * p10)
    }
    /** Step of hours, at least `raw`; beyond a week whole days (200 -> 216). */
    function hourStep(raw) {
        for (let i = 0; i < hourSteps.length; i++) {
            if (hourSteps[i] >= raw) {
                return hourSteps[i]
            }
        }
        return Math.ceil(raw / 24) * 24
    }
    function powerOf(x) {
        return Math.pow(10, Math.floor(Math.log(x) / Math.LN10))
    }

    /** Decimals `x` needs, at most `maxDecimals`: 0.25 -> 2, 2.5 -> 1, 5 -> 0. */
    function decimalsOf(x, slack = math.tolerance) {
        for (let d = 0; d < maxDecimals; d++) {
            const scale = Math.pow(10, d)
            if (Math.abs(x - Math.round(x * scale) / scale) <= slack) {
                return d
            }
        }
        return maxDecimals
    }

    /** A number with the locale's decimal point and nothing else changed: thousands stay ungrouped. */
    function numberText(x, locale) {
        return String(x).replace(".", locale.decimalPoint)
    }

    /**
     * One axis { lo, hi, step }. `min` / `max` fix an end (NaN: the data's `from` / `to`,
     * rounded out to the step). An empty span (one value, or the data beyond a fixed end)
     * grows by one on the free side, by ±0.5 when both are free or both fixed. A fixed end
     * never moves.
     */
    function axis(min, max, from, to, ticks) {
        const fixedLo = isFinite(min)
        const fixedHi = isFinite(max)
        let lo = fixedLo ? min : from
        let hi = fixedHi ? max : to
        if (!(hi > lo)) {
            if (fixedLo !== fixedHi) {
                hi = fixedLo ? lo + 1 : hi
                lo = fixedLo ? lo : hi - 1
            } else {
                lo -= 0.5
                hi += 0.5
            }
        }
        const step = niceStep((hi - lo) / ticks)
        return {
            lo: fixedLo ? lo : Math.floor(lo / step + tolerance) * step,
            hi: fixedHi ? hi : Math.ceil(hi / step - tolerance) * step,
            step: step
        }
    }
    /**
     * Both axes at the same units per pixel on a `w` x `h` plot with `tx` / `ty` ticks:
     * { x0, x1, y0, y1, xStep, yStep }; the shorter axis grows around its centre.
     */
    function equalUnits(xs, ys, w, h, tx, ty) {
        // The axis with fewer pixels per unit sets the scale.
        const perPx = Math.max((xs.hi - xs.lo) / w, (ys.hi - ys.lo) / h)
        const xc = (xs.lo + xs.hi) / 2
        const yc = (ys.lo + ys.hi) / 2
        const step = Math.max(niceStep(perPx * w / tx), niceStep(perPx * h / ty))
        return {
            x0: xc - perPx * w / 2, x1: xc + perPx * w / 2,
            y0: yc - perPx * h / 2, y1: yc + perPx * h / 2,
            xStep: step, yStep: step
        }
    }
    /** The multiples of `step` from `lo` to `hi`. */
    function ticks(lo, hi, step) {
        const out = []
        for (let v = Math.ceil(lo / step - tolerance) * step; v <= hi + step * tolerance && out.length < maxTicks; v += step) {
            out.push(Math.abs(v) < step * tolerance ? 0 : v)
        }
        return out
    }
    /**
     * The ticks to draw, [{ value, label }]: the own `marks` inside `lo` … `hi`, else `values`
     * written with `digits` decimals.
     */
    function tickItems(marks, values, lo, hi, digits) {
        const out = []
        if (marks && marks.length > 0) {
            const slack = (hi - lo) * tolerance
            for (let i = 0; i < marks.length; i++) {
                const m = marks[i]
                if (m && isFinite(m.value) && m.value >= lo - slack && m.value <= hi + slack) {
                    out.push({ value: Number(m.value), label: String(m.label) })
                }
            }
            return out
        }
        for (let i = 0; i < values.length; i++) {
            out.push({ value: values[i], label: Number(values[i]).toLocaleString(Qt.locale(), 'f', digits) })
        }
        return out
    }
}
