import QtQuick
import "."

/**
 * Input level (Kante 1.23, for Kontra): RMS as a bar, the peak as a tick, on a scale of
 * −rangeDb..0 dBFS with three zones: too quiet, good, too loud. The zone the peak is in
 * is named in words (its label bold and underlined), so it never hangs on colour; `clipped` lights the clip box with its word and a cross.
 * Narrow, zone labels that would overlap go (the peak's zone stays); the accessible name and the
 * tooltip then list all zones. Right to left, title and value swap sides; the scale does not.
 * The bar is not what counts: a tooltip on hover says so, and `showLegend` (1.87) puts a key for
 * bar and tick under the zones.
 *
 *   peakDb, rmsDb   levels in dBFS (≤ 0; below −rangeDb is silence)
 *   clipped         the input clipped (the app holds it for a while)
 *   rangeDb         scale depth (default 60)
 *   quietDb, loudDb zone limits for the peak (default −36 and −6)
 *   showLegend      the key under the meter (default false, it adds height): averageText for
 *                   the bar, peakMarkText for the tick
 *   hintText        the tooltip
 */
Item {
    id: meter

    property real peakDb: -120
    property real rmsDb: -120
    property bool clipped: false
    property real rangeDb: 60
    property real quietDb: -36
    property real loudDb: -6
    property string title: qsTr("Input")
    property string quietText: qsTr("too quiet")
    property string goodText: qsTr("good")
    property string loudText: qsTr("too loud")
    property string clipText: qsTr("Clipping")
    property string accessibleName: qsTr("Input level")
    property bool showLegend: false
    property string averageText: qsTr("Average")
    property string peakMarkText: qsTr("Peak, this counts")
    property string hintText: qsTr("The bar shows the average, the line the peak; the peak counts.")

    /** "quiet", "good", "loud" or "clip". */
    readonly property string zone: clipped ? "clip" : peakDb > loudDb ? "loud" : peakDb < quietDb ? "quiet" : "good"
    readonly property string zoneText: zone === "clip" ? clipText : zone === "loud" ? loudText : zone === "quiet" ? quietText : goodText
    readonly property string peakText: peakDb <= -rangeDb ? "−∞ dB" : (peakDb < -0.05 ? "−" : "") + Math.abs(peakDb).toFixed(0) + " dB"

    readonly property real clipWidth: Math.round(clipMetrics.width + KanteStyle.unit(30))
    readonly property real trackWidth: Math.max(1, width - clipWidth - KanteStyle.unit(8))
    readonly property real trackHeight: KanteStyle.unit(16)
    function xOf(db) {
        return Math.max(0, Math.min(1, (db + rangeDb) / rangeDb)) * trackWidth
    }

    implicitWidth: KanteStyle.unit(420)
    implicitHeight: head.height + trackHeight + zones.height + KanteStyle.unit(12)
                    + (showLegend ? legend.height + KanteStyle.unit(6) : 0)

    // "Zones: too quiet, good, too loud" while a label is missing, else empty.
    readonly property string leftOutText: quietZone.shown && goodZone.shown && loudZone.shown ? ""
        : qsTr("Zones: %1").arg([quietText, goodText, loudText].join(", "))

    Accessible.role: Accessible.ProgressBar
    Accessible.name: leftOutText === "" ? accessibleName : accessibleName + ". " + leftOutText
    // The zone follows the peak, not the bar; clipping is no zone of the peak's level.
    Accessible.description: zone === "clip" ? peakText + ", " + zoneText
                            : qsTr("%1, %2 by the peak").arg(peakText).arg(zoneText)

    KanteHoverTip {
        objectName: "levelTip"
        text: [meter.hintText, meter.leftOutText].filter(function (s) { return s !== "" }).join("\n")
    }

    TextMetrics {
        id: clipMetrics
        font: KanteStyle.labelFont()
        text: KanteStyle.caps(meter.clipText, font)
    }

    Item {
        id: head
        width: meter.width
        height: Math.max(titleText.height, valueText.height)
        KanteText {
            id: titleText
            // Anchored, so that it changes sides with the value when mirrored.
            anchors.left: parent.left
            text: KanteStyle.caps(meter.title, font)
            Accessible.name: meter.title
            color: KanteStyle.mutedTextColor
            font: KanteStyle.labelFont()
        }
        KanteText {
            id: valueText
            anchors.right: parent.right
            objectName: "levelValue"
            text: meter.peakText
            color: KanteStyle.textColor
            font: KanteStyle.monoFont(KanteStyle.defaultFont.pointSize, true)
        }
    }

    // Track: zones as ground, RMS bar, peak tick.
    Item {
        id: track
        y: head.height + KanteStyle.unit(4)
        width: meter.trackWidth
        height: meter.trackHeight
        Rectangle { anchors.fill: parent; color: KanteStyle.sunkenColor; border.width: 1; border.color: KanteStyle.frameColor }
        Rectangle {
            x: meter.xOf(meter.loudDb)
            width: parent.width - x
            height: parent.height
            color: KanteStyle.tintWarnColor
        }
        Rectangle {
            x: 1
            y: Math.round(parent.height * 0.2)
            width: Math.max(0, meter.xOf(meter.rmsDb) - 1)
            height: Math.round(parent.height * 0.6)
            color: KanteStyle.focusColor
        }
        Rectangle {
            visible: meter.peakDb > -meter.rangeDb
            x: Math.min(parent.width - width, meter.xOf(meter.peakDb))
            width: Math.max(2, KanteStyle.unit(3))
            height: parent.height
            color: KanteStyle.strongTextColor
        }
        // Zone limits
        Repeater {
            model: [meter.quietDb, meter.loudDb]
            delegate: Rectangle {
                required property var modelData
                x: meter.xOf(modelData)
                y: -KanteStyle.unit(3)
                width: 1
                height: parent.height + KanteStyle.unit(6)
                color: KanteStyle.mutedTextColor
            }
        }
    }

    // Clip box: word always there, filled with a cross when clipped.
    Rectangle {
        x: meter.width - width
        width: meter.clipWidth
        height: meter.trackHeight + KanteStyle.unit(4)
        anchors.verticalCenter: track.verticalCenter
        color: meter.clipped ? KanteStyle.negativeTextColor : "transparent"
        border.width: meter.clipped ? 0 : 1
        border.color: KanteStyle.frameColor
        Row {
            anchors.centerIn: parent
            spacing: KanteStyle.unit(4)
            KanteNoteMark {
                visible: meter.clipped
                anchors.verticalCenter: parent.verticalCenter
                width: KanteStyle.unit(12)
                height: width
                noteState: "wrong"
                color: KanteStyle.onStateColor
            }
            KanteText {
                text: KanteStyle.caps(meter.clipText, font)
                Accessible.name: meter.clipText
                color: meter.clipped ? KanteStyle.onStateColor : KanteStyle.disabledTextColor
                font: KanteStyle.labelFont()
            }
        }
    }

    // One zone's label under its stretch of the track; bold and underlined when the peak is in it.
    component ZoneLabel: Item {
        id: zone
        property real from
        property real to
        property alias text: word.text
        property bool on: false
        property bool shown: true

        // Centred on the zone, kept inside the track (the loud zone is narrow); a word wider than
        // the track may use the whole meter.
        readonly property real start: {
            const room = word.width > meter.trackWidth ? meter.width : meter.trackWidth
            return Math.max(0, Math.min(room - word.width, (meter.xOf(from) + meter.xOf(to) - word.width) / 2))
        }
        readonly property real end: start + word.width

        x: start
        width: word.width
        height: parent.height
        visible: shown

        KanteText {
            id: word
            color: zone.on ? KanteStyle.strongTextColor : KanteStyle.mutedTextColor
            font.family: zoneMetrics.font.family
            font.pointSize: zoneMetrics.font.pointSize
            font.capitalization: zoneMetrics.font.capitalization
            font.letterSpacing: zoneMetrics.font.letterSpacing
            font.bold: zone.on
        }
        Rectangle {
            visible: zone.on
            y: word.height + 1
            width: word.width
            height: 2
            color: KanteStyle.textColor
        }
    }

    // Zone labels under the track. The peak's zone always shows; the others, from the left,
    // only where they touch no label that shows.
    Item {
        id: zones
        objectName: "levelZones"
        y: track.y + track.height + KanteStyle.unit(6)
        width: meter.trackWidth
        height: zoneMetrics.height + KanteStyle.unit(4)
        // Which of quiet, good, loud show. One binding over zone and places: labels that read
        // each other's `shown` looped while the zone changed.
        readonly property var fits: {
            const labels = [quietZone, goodZone, loudZone]
            const peak = meter.zone === "quiet" ? 0 : meter.zone === "good" ? 1 : 2
            const gap = KanteStyle.unit(6)
            const taken = [labels[peak]]
            return labels.map((label, i) => {
                if (i === peak) {
                    return true
                }
                const clear = taken.every(o => label.end + gap <= o.start || o.end + gap <= label.start)
                if (clear) {
                    taken.push(label)
                }
                return clear
            })
        }
        TextMetrics { id: zoneMetrics; font: KanteStyle.labelFont(); text: "Ag" }
        ZoneLabel {
            id: quietZone
            from: -meter.rangeDb
            to: meter.quietDb
            text: meter.quietText
            on: meter.zone === "quiet"
            shown: zones.fits[0]
        }
        ZoneLabel {
            id: goodZone
            from: meter.quietDb
            to: meter.loudDb
            text: meter.goodText
            on: meter.zone === "good"
            shown: zones.fits[1]
        }
        ZoneLabel {
            id: loudZone
            from: meter.loudDb
            to: 0
            text: meter.loudText
            on: meter.zone === "loud" || meter.zone === "clip"
            shown: zones.fits[2]
        }
    }

    // Key to the two marks of the track, over the full width.
    KanteLegend {
        id: legend
        objectName: "levelLegend"
        visible: meter.showLegend
        y: zones.y + zones.height + KanteStyle.unit(6)
        width: meter.width
        model: [
            { color: KanteStyle.focusColor, text: meter.averageText, marker: "bar" },
            { color: KanteStyle.strongTextColor, text: meter.peakMarkText, marker: "tick" }
        ]
    }
}
