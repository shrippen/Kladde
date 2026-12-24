import QtQuick
import QtQuick.Shapes
import "."

/**
 * Filled and/or stroked polygon with the top-right corner cut off and, for
 * primary buttons, dialogs and the install box, a second cut at the bottom-left.
 * The base of every cut Kante shape. A stroke is drawn inside the item.
 * With `KanteStyle.corners` Stepped the cuts become stairs (KanteOutline).
 */
Shape {
    id: poly

    property color fillColor: "transparent"
    property color strokeColor: "transparent"
    property real strokeWidth: 0
    property real cutTopRight: KanteStyle.chamfer
    property real cutBottomLeft: 0
    /** With stepped corners: all four, or only the upper two (a tab). */
    property int steppedSides: KanteOutline.Stepped.All
    /** Distance of the outline from the item edge (a stroke is centred on it). */
    property real inset: strokeWidth > 0 ? strokeWidth / 2 : 0

    // A stair has no slant to smooth; blended pixels would blur it.
    antialiasing: !KanteOutline.stepped(cutTopRight, cutBottomLeft)

    ShapePath {
        fillColor: poly.fillColor
        strokeColor: poly.strokeColor
        strokeWidth: poly.strokeWidth > 0 ? poly.strokeWidth : -1
        joinStyle: ShapePath.MiterJoin

        PathPolyline {
            path: KanteOutline.points(poly.width, poly.height, poly.inset, poly.cutTopRight,
                                      poly.cutBottomLeft, poly.steppedSides)
        }
    }
}
