import QtQuick
import "."

/**
 * The ground both wheels (KanteDetentWheel, KanteZoomWheel) lie on over a live picture: dark
 * enough that they are read over a white one, with the frame, or the focus ring in its place.
 */
KantePolygon {
    property bool focused: false

    fillColor: Qt.alpha(KanteStyle.stageColor, 0.75)
    strokeColor: focused ? KanteStyle.focusColor : Qt.alpha(KanteStyle.stageTextColor, 0.4)
    strokeWidth: focused ? 2 : KanteStyle.borderWidth
    cutTopRight: KanteStyle.cutSmall
}
