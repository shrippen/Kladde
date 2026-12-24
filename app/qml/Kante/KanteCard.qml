import QtQuick
import QtQuick.Shapes
import "."

/**
 * Card surface: filled polygon with the top-right corner cut off and an
 * optional 4 px accent bar along the top edge and down the cut. With chamfer 0 it is a plain
 * rectangle. `chamferBottom` adds the second cut bottom-left (dialogs, install
 * box); `mirrored` swaps left and right. `interactive` makes it a link card: under the pointer the cut opens
 * and the card lifts 3 px (Kante only). With `KanteStyle.corners` Stepped all four corners
 * step and the cut does not open. Used for Kante surfaces only; System
 * views keep their own Rectangles.
 */
Item {
    id: card

    property color color: KanteStyle.cardColor
    /** Accent bar on top; "transparent" for none. */
    property color barColor: "transparent"
    property int barHeight: KanteStyle.unit(4)
    property int chamfer: KanteStyle.chamfer
    /** Second cut at the bottom-left corner (0: none). */
    property int chamferBottom: 0
    property color borderColor: "transparent"
    /** Cut top left instead of top right (a drawer: the cut faces the content). */
    property bool mirrored: false
    /** A link card: the cut opens and the card lifts under the pointer. */
    property bool interactive: false
    readonly property bool hovered: hover.hovered
    /** Square: styles that read background.radius (Material menus, dialogs) get 0. */
    readonly property int radius: 0

    property real grow: interactive && hovered && KanteStyle.themed ? KanteStyle.unit(12) : 0
    Behavior on grow { NumberAnimation { duration: KanteStyle.duration; easing.type: Easing.OutCubic } }

    transform: Translate {
        y: card.grow > 0 ? -KanteStyle.unit(3) : 0
        Behavior on y { NumberAnimation { duration: KanteStyle.duration; easing.type: Easing.OutCubic } }
    }

    // The box of a control (field, segment, chip, message, step): a plain Rectangle, stepped with
    // `KanteStyle.corners` Stepped (not in System). Set `fill` and `line`, not color and border.
    component Box: Rectangle {
        id: box

        property color fill: "transparent"
        property color line: "transparent"
        property int lineWidth: 0
        readonly property bool stepped: KanteOutline.stepped(KanteStyle.chamferSmall, 0)
        /** How far the stairs reach along each edge, for bars between them; 0 if square. */
        readonly property real reach: KanteOutline.reach(width, height, KanteStyle.chamferSmall)

        color: stepped ? "transparent" : fill
        border.width: stepped ? 0 : lineWidth
        border.color: line

        Loader {
            anchors.fill: parent
            active: box.stepped
            sourceComponent: KantePolygon {
                fillColor: box.fill
                strokeColor: box.line
                strokeWidth: box.lineWidth
                cutTopRight: KanteStyle.chamferSmall
                // As the card: the software renderer would draw past a scroll area's clip.
                layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
            }
        }
    }

    HoverHandler {
        id: hover
        enabled: card.interactive
    }

    Shape {
        anchors.fill: parent
        antialiasing: !KanteOutline.stepped(card.chamfer, card.chamferBottom)
        // The software renderer draws a Shape outside the clip of its ancestors (a card out of
        // view in a scroll area showed over what lies below). As a layer it is an image and
        // clipped. Only the Shape: a layer around a scroll area's content turned its transparent
        // parts black when the content held underlined text. A card nobody sees needs no image.
        layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
        transform: Scale { xScale: card.mirrored ? -1 : 1; origin.x: card.width / 2 }

        ShapePath {
            fillColor: card.color
            strokeColor: card.borderColor
            strokeWidth: card.borderColor.a > 0 ? 1 : -1

            // A border on a stair lies inside, on whole pixels.
            PathPolyline {
                readonly property bool inner: card.borderColor.a > 0
                    && KanteOutline.stepped(card.chamfer, card.chamferBottom)
                path: KanteOutline.points(card.width, card.height, inner ? 0.5 : 0, card.chamfer + card.grow,
                                          card.chamferBottom, KanteOutline.Stepped.All)
            }
        }

        // Accent bar: along the top and on down the cut; without a cut it ends with the card.
        ShapePath {
            fillColor: card.barColor
            strokeWidth: -1
            PathPolyline {
                path: KanteOutline.bar(card.width, card.height, card.barHeight, card.chamfer + card.grow,
                                       card.chamferBottom)
            }
        }
    }
}
