import QtQuick
import "."

/**
 * Scroll bar (Kante): a track the full length and a handle sized by the share of the content in
 * view. Upright by default, shared by KanteScrollArea and KanteListView: it does not scroll
 * anything itself; the owner binds the three measures, answers the signals and moves.
 *   viewLength     length of the visible part, along the bar
 *   contentLength  length of the whole content
 *   position       the scroll position (contentY)
 *   dragTo(y)     the handle was dragged to this position
 *   page(dir)     the track was clicked; -1 back, 1 on
 *   grabbed()     the handle was pressed
 *   pageStep      how far one page goes
 *   overflows     the content is longer than the view: a bar is needed
 * `viewHeight` and `contentHeight` are the older names of the two lengths.
 * Anchor it at the right edge and set `visible` and `width` from outside.
 *
 * With `sideways` set to a Flickable the bar lies flat and scrolls it itself: the measures are
 * then widths and contentX. Set `visible`, `width` and `height` from outside.
 */
Item {
    id: bar
    objectName: "kanteScrollBar"

    property Flickable sideways: null
    property real viewLength: sideways ? sideways.width : 0
    property real contentLength: sideways ? sideways.contentWidth : 0
    property real position: sideways ? sideways.contentX : 0
    property alias viewHeight: bar.viewLength
    property alias contentHeight: bar.contentLength

    signal dragTo(real y)
    signal page(int direction)
    signal grabbed()

    // A page keeps a tenth of the view, so the eye finds its place again.
    readonly property real pageShare: 0.9
    readonly property real pageStep: viewLength * pageShare
    // Half a pixel of slack: fractional lengths that only differ by rounding need no bar.
    readonly property bool overflows: contentLength > viewLength + 0.5

    readonly property real maxPosition: Math.max(0, contentLength - viewLength)
    readonly property real length: sideways ? width : height
    readonly property real minHandle: KanteStyle.unit(28)
    readonly property real handleLength: Math.min(length, Math.max(minHandle, length * viewLength / Math.max(1, contentLength)))
    readonly property real room: Math.max(1, length - handleLength)
    readonly property real handleStart: maxPosition > 0 ? bounded(position) / maxPosition * room : 0
    readonly property alias maxY: bar.maxPosition
    readonly property alias handleHeight: bar.handleLength
    readonly property alias handleY: bar.handleStart

    /** `pos` kept within what can be scrolled. */
    function bounded(pos) {
        return Math.max(0, Math.min(maxPosition, pos))
    }

    function slide(x) {
        if (sideways) {
            sideways.contentX = bounded(x)
        }
    }

    onDragTo: function (y) {
        slide(y)
    }
    onPage: function (direction) {
        slide(position + direction * pageStep)
    }

    Rectangle {
        id: track
        anchors.fill: parent
        color: KanteStyle.sunkenColor
        radius: KanteStyle.edgeRadius
        border.width: KanteStyle.borderWidth
        border.color: KanteStyle.ruleColor
    }

    Rectangle {
        id: handle
        objectName: "kanteScrollHandle"
        x: bar.sideways ? bar.handleStart : KanteStyle.borderWidth
        y: bar.sideways ? KanteStyle.borderWidth : bar.handleStart
        width: bar.sideways ? bar.handleLength : parent.width - 2 * KanteStyle.borderWidth
        height: bar.sideways ? parent.height - 2 * KanteStyle.borderWidth : bar.handleLength
        radius: KanteStyle.edgeRadius
        color: mouse.dragging ? KanteStyle.focusColor : (mouse.containsMouse ? KanteStyle.accentColor : KanteStyle.mutedTextColor)
        Behavior on color {
            ColorAnimation { duration: KanteStyle.durationFast }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        // Inside a ListView the list would take a drag over after the drag threshold.
        preventStealing: true
        property bool dragging: false
        property real grabbedAt: 0

        // Where the pointer is along the bar.
        function along(e) {
            return bar.sideways ? e.x : e.y
        }

        onPressed: function (e) {
            const at = along(e)
            const onHandle = at >= bar.handleStart && at <= bar.handleStart + bar.handleLength
            if (!onHandle) {
                // Click on the track: one page towards the click.
                bar.page(at < bar.handleStart ? -1 : 1)
                return
            }
            dragging = true
            grabbedAt = at - bar.handleStart
            bar.grabbed()
        }
        onPositionChanged: function (e) {
            if (!dragging) {
                return
            }
            bar.dragTo((along(e) - grabbedAt) / bar.room * bar.maxPosition)
        }
        onReleased: dragging = false
        onCanceled: dragging = false
    }
}
