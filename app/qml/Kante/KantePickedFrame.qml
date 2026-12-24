import QtQuick
import "."

/**
 * The look of a lifted tile (drag and drop): cyan frame, tint and a square handle bottom right.
 * Fill the tile with it and show it while the tile is picked (`KanteTile.picked`, `KanteBento`).
 */
Rectangle {
    id: frame

    // On a stepped card the frame and its handle keep out of the notches.
    readonly property bool stepped: KanteOutline.stepped(KanteStyle.chamferSmall, 0)
    readonly property real stair: KanteOutline.reach(width, height, KanteStyle.chamferSmall)
    readonly property color tone: KanteStyle.tint(KanteStyle.focusColor, 0.14)

    color: stepped ? "transparent" : tone
    border.width: stepped ? 0 : 2
    border.color: KanteStyle.focusColor

    Loader {
        anchors.fill: parent
        active: frame.stepped
        sourceComponent: KantePolygon {
            fillColor: frame.tone
            strokeColor: KanteStyle.focusColor
            strokeWidth: 2
            cutTopRight: KanteStyle.chamferSmall
        }
    }
    Rectangle {
        width: KanteStyle.unit(10)
        height: width
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: frame.stepped ? frame.stair : 2
        color: KanteStyle.focusColor
    }
}
