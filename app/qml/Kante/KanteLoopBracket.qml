import QtQuick
import "."

/**
 * The loop range of the note views: a tint with bracket edges ([ and ]), so it does not rest
 * on colour alone. The view gives position and size. Not for apps.
 *
 *   flow              Across: time runs to the right (staffs, KanteTabLane), edges left and
 *                     right; Up: time runs upwards (KanteKeyLane), edges bottom and top
 *   atStart, atEnd    the loop starts / ends here (edge drawn), else it runs on (open)
 */
Item {
    id: bracket

    enum Flow {
        Across,
        Up
    }

    property int flow: KanteLoopBracket.Flow.Across
    property bool atStart: true
    property bool atEnd: true

    Rectangle { anchors.fill: parent; color: KanteStyle.tintHighlightColor }

    // The two edges, start first: a 2 px spine with a tick towards the inside at both ends.
    Repeater {
        model: 2
        delegate: Item {
            id: edge
            required property int index
            readonly property bool start: index === 0
            readonly property bool up: bracket.flow === KanteLoopBracket.Flow.Up

            visible: start ? bracket.atStart : bracket.atEnd
            x: up || start ? 0 : bracket.width - width
            y: up && start ? bracket.height - height : 0
            width: up ? bracket.width : KanteStyle.unit(8)
            height: up ? KanteStyle.unit(8) : bracket.height

            // Spine, on the outer side.
            Rectangle {
                x: edge.up || edge.start ? 0 : edge.width - width
                y: edge.up && edge.start ? edge.height - height : 0
                width: edge.up ? edge.width : 2
                height: edge.up ? 2 : edge.height
                color: KanteStyle.focusColor
            }
            // Ticks.
            Rectangle { width: edge.up ? 2 : edge.width; height: edge.up ? edge.height : 2; color: KanteStyle.focusColor }
            Rectangle {
                x: edge.up ? edge.width - 2 : 0
                y: edge.up ? 0 : edge.height - 2
                width: edge.up ? 2 : edge.width
                height: edge.up ? edge.height : 2
                color: KanteStyle.focusColor
            }
        }
    }
}
