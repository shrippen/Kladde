import QtQuick
import "."

/**
 * The lines of KanteTabStaff and KanteBassStaff, without their notation: one delegate per line
 * on show, kept while it stays in view (1.81). A page turn builds only the line that comes in,
 * the others move up and the top one fades out (A2); lines that come or go when the room
 * changes fade in or out, the rest move to their place (A1). The staff sets `delegate` to a
 * KanteStaffLines.Line with its notation inside. Not for apps.
 */
ListView {
    id: view

    /** The staff: its `lineCache`, `lineRevision`, `emptyLayout`, `systemHeight`, `grown`, loop
     *  and bars. */
    property var owner: null
    /** The staff's KanteStaffFrame: the lines on show and how they come and go. */
    property var room: null
    /** Distance of two lines of the staff: a new one grows or shrinks the drawn lines. */
    property real unit: 0

    objectName: "staffLines"
    anchors.fill: parent
    interactive: false
    currentIndex: -1
    model: room.lineModel
    add: room.lineAdd
    remove: room.lineRemove
    displaced: room.lineDisplaced

    /** One line: its layout `lay`, its part of the loop `loops`, and `holdsBar`. */
    component Line: Item {
        id: line

        required property int lineIndex
        /** The KanteStaffLines that holds the line. */
        property var view: null
        // Null only while the staff is destroyed: the bindings then keep or empty what they
        // drew instead of reading from it.
        readonly property var owner: view.owner
        readonly property var lay: !owner ? lay
            : owner.lineRevision >= 0 && owner.lineCache[lineIndex] ? owner.lineCache[lineIndex] : owner.emptyLayout
        readonly property var loops: !owner ? []
            : owner.loopLayout(lineIndex * owner.perSystem, owner.perSystem, owner.layoutSize.width,
                               owner.barList, owner.loopStart, owner.loopEnd)
        /** The current bar stands on this line. */
        readonly property bool holdsBar: owner !== null && Math.floor(owner.currentBar / owner.perSystem) === lineIndex
            && owner.barList.length > 0

        width: view.width
        height: owner ? owner.systemHeight : height

        // A new unit (the room changed, a line came or went) grows or shrinks the line from its
        // old size instead of jumping (A1); its slot moves along.
        property real shownUnit: 0
        property real zoom: 1
        Component.onCompleted: shownUnit = view.unit
        onLayChanged: {
            if (KanteStyle.animate && owner.grown && shownUnit > 0 && Math.abs(shownUnit - view.unit) > 0.01) {
                zoomAnim.from = shownUnit / view.unit
                zoomAnim.restart()
            }
            shownUnit = view.unit
        }
        NumberAnimation { id: zoomAnim; target: line; property: "zoom"; to: 1; duration: KanteStyle.duration; easing.type: Easing.OutCubic }
        Behavior on height {
            enabled: KanteStyle.animate && line.owner !== null && line.owner.grown && line.shownUnit > 0
            NumberAnimation { duration: KanteStyle.duration; easing.type: Easing.OutCubic }
        }
        // Up or down only: the width stays, a sideways slide read as a jerk (Kontra 12.11.).
        transform: Scale { yScale: line.zoom }
    }
}
