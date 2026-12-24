import QtQuick
import QtQuick.Shapes
import QtQuick.Controls as QQC2
import QtQuick.Templates as T
import "."

/**
 * Picture tile (Kante 1.86, from Kaiwa): a framed picture with its words below on the page, to pick
 * one of several things that are known by their picture, such as the units of a learning path.
 * (`KanteOptionTile` puts a picture inside a card.)
 *
 *   ┌────────────────╲ ┐
 *   │ picture 2 : 1  [badge]
 *   └──────────────────┘
 *   Title
 *   META
 *
 *   media      the picture (default property); it fills the slot with `anchors.fill: parent`
 *   aspect     width over height of the picture, 2 by default
 *   tone       colour of the 4 px frame; it follows `KanteStyle.corners`
 *   title      wraps
 *   meta       a small line under it, in `metaColor`
 *   badge      a pill at the picture's top right, `badgeState` a `KantePill.State`; none when
 *              empty, elided when wider than the picture
 *   dimmed     a scrim over the picture, the title muted (say why in `meta`)
 *   selected   a frame around picture and words; the tile never sets it itself. Keyboard focus:
 *              the frame in the focus colour, further in on a selected tile; hover: a faint one
 *   reading    what a screen reader hears: title, meta and badge unless set
 * Space, Return and Enter click; `doubleClicked` as any button.
 */
T.AbstractButton {
    id: tile

    default property alias media: slot.data
    property real aspect: 2
    property color tone: KanteStyle.frameColor
    property string title: ""
    property string meta: ""
    property color metaColor: KanteStyle.mutedTextColor
    property string badge: ""
    property int badgeState: KantePill.State.Off
    property bool dimmed: false
    property bool selected: false
    property string reading: [title, meta, badge].filter(part => part !== "").join(", ")

    readonly property int frameWidth: KanteStyle.unit(4)
    readonly property int ringWidth: KanteStyle.unit(2)
    // A deeper cut than twice the frame would show the picture's corner beyond it.
    readonly property int frameCut: Math.min(KanteStyle.chamferSmall, 2 * frameWidth)

    padding: KanteStyle.unit(8)
    implicitWidth: KanteStyle.unit(200)
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true

    Keys.onReturnPressed: event => KanteStyle.pressByKey(tile, event)
    Keys.onEnterPressed: event => KanteStyle.pressByKey(tile, event)

    Accessible.role: Accessible.Button
    Accessible.name: reading
    Accessible.selectable: true
    Accessible.selected: selected

    // A band `thickness` wide along the item's outline, cut or stepped like every Kante surface.
    component Band: Shape {
        id: band
        property color color
        property real thickness
        property real cut
        readonly property real innerCut: Math.max(0, cut - thickness * (2 - Math.SQRT2))
        antialiasing: !KanteOutline.stepped(cut, 0)
        // As KanteCard: the software renderer would draw past the clip of a scroll area.
        layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
        ShapePath {
            fillColor: band.color
            fillRule: ShapePath.OddEvenFill
            strokeWidth: -1
            PathMultiline {
                paths: [KanteOutline.points(band.width, band.height, 0, band.cut, 0, KanteOutline.Stepped.All),
                        KanteOutline.points(band.width, band.height, band.thickness, band.innerCut, 0,
                                            KanteOutline.Stepped.All)]
            }
        }
    }

    background: Item {
        Band {
            objectName: "ring"
            anchors.fill: parent
            visible: tile.selected || tile.visualFocus || tile.hovered
            color: tile.selected ? KanteStyle.mutedTextColor
                 : tile.visualFocus ? KanteStyle.focusColor : KanteStyle.frameColor
            thickness: tile.ringWidth
            cut: KanteStyle.chamferSmall
        }
        Band {
            objectName: "innerRing"
            anchors.fill: parent
            anchors.margins: tile.ringWidth
            visible: tile.selected && tile.visualFocus
            color: KanteStyle.focusColor
            thickness: tile.ringWidth
            cut: KanteStyle.chamferSmall
        }
    }

    // A column, so a tile stretched by its row keeps the words at the top.
    contentItem: Column {
        spacing: KanteStyle.unit(4)

        Item {
            objectName: "pictureFrame"
            width: parent.width
            height: Math.round((width - 2 * tile.frameWidth) / tile.aspect) + 2 * tile.frameWidth

            Item {
                id: slot
                anchors.fill: parent
                anchors.margins: tile.frameWidth
                clip: true
            }
            Rectangle {
                objectName: "scrim"
                anchors.fill: slot
                visible: tile.dimmed
                color: KanteStyle.scrimColor
            }
            // Over the picture: the frame covers the notches of a stair and the cut. A tone may be
            // translucent, so it lies on a band of the page's colour.
            Band {
                anchors.fill: parent
                color: KanteStyle.backgroundColor
                thickness: tile.frameWidth
                cut: tile.frameCut
            }
            Band {
                anchors.fill: parent
                color: tile.tone
                thickness: tile.frameWidth
                cut: tile.frameCut
            }
            // The pill has no ground of its own.
            Rectangle {
                objectName: "badge"
                anchors.top: slot.top
                anchors.right: slot.right
                anchors.margins: tile.frameWidth
                visible: tile.badge !== ""
                width: Math.min(pill.implicitWidth, slot.width - 2 * tile.frameWidth)
                height: pill.height
                color: KanteStyle.backgroundColor

                KantePill {
                    id: pill
                    width: parent.width
                    status: tile.badgeState
                    text: tile.badge
                    decorative: true
                }
            }
        }
        KanteLabel {
            objectName: "title"
            width: parent.width
            text: KanteStyle.caps(tile.title, font)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            // As a level 3 KanteHeading, which keeps its colour in Kante.
            font: KanteStyle.titleFont(KanteStyle.defaultFont.pointSize * 1.3)
            color: tile.dimmed ? KanteStyle.mutedTextColor : KanteStyle.strongTextColor
            Accessible.ignored: true
        }
        KanteLabel {
            objectName: "meta"
            width: parent.width
            visible: tile.meta !== ""
            text: KanteStyle.caps(tile.meta, font)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font: KanteStyle.labelFont()
            color: tile.metaColor
            Accessible.ignored: true
        }
    }
}
