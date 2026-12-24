import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import "."

/**
 * A card with a tail towards who speaks (for Kaiwa; web: none). Any content, stacked; the
 * card hugs its implicit width and is never wider than the item. Content that wraps takes
 * `Layout.fillWidth`, a KanteRubyText also `Layout.preferredWidth: lineWidth()`, so it grows
 * again with its room. The tail sits near the start of `side`, inside the item:
 *
 *   Left   ┌──────        Cut      cut top right, a smooth triangle
 *         ◄│ text         Stepped  stairs on the corners and on the tail
 *          └──────        System: square corners
 *
 * With `side` Right a wider item keeps the card at its right edge, by the speaker.
 * Surface only: a screen reader hears the content.
 *
 *   KanteSpeechBubble { side: KanteSpeechBubble.Side.Top; QQC2.Label { text: "いらっしゃいませ" } }
 */
Item {
    id: bubble

    enum Side { Left, Right, Top, Bottom }

    property int side: KanteSpeechBubble.Side.Left
    property color color: KanteStyle.cardColor
    default property alias content: body.data

    readonly property bool _sideways: side === KanteSpeechBubble.Side.Left || side === KanteSpeechBubble.Side.Right
    readonly property int _cut: KanteStyle.chamfer
    readonly property bool _stepped: KanteOutline.stepped(_cut, 0)

    readonly property int _padding: KanteStyle.unit(12)
    // The tail: two stair steps far, four wide.
    readonly property int _step: KanteStyle.cornerStep
    readonly property int _depth: 2 * _step
    readonly property int _base: 4 * _step

    // The tail keeps clear of the top right cut, with straight edge between, and of the stairs at
    // the far end. A stepped tail would merge with a corner stair (as far as _depth): it starts
    // two steps after it and ends one before the next.
    readonly property int _cutStart: side === KanteSpeechBubble.Side.Right ? Math.max(_padding, _cut + _depth) : _padding
    readonly property int _cutEnd: side === KanteSpeechBubble.Side.Top ? _cut + _depth : _depth
    readonly property int _start: _stepped ? Math.max(_cutStart, 2 * _depth) : _cutStart
    readonly property int _end: _stepped ? Math.max(_cutEnd, _depth + _step) : _cutEnd
    readonly property int _edge: _start + _base + _end

    readonly property int _cardImplicitWidth: Math.ceil(Math.max(body.implicitWidth + 2 * _padding,
                                                                 _sideways ? 0 : _edge))
    readonly property int _cardImplicitHeight: Math.ceil(Math.max(body.implicitHeight + 2 * _padding,
                                                                  _sideways ? _edge : 0))

    // The card inside the item, beside its tail; whole pixels for the stairs.
    readonly property int _cardWidth: Math.round(Math.min(width - (_sideways ? _depth : 0), _cardImplicitWidth))
    readonly property int _cardHeight: Math.round(height - (_sideways ? 0 : _depth))
    readonly property int _cardX: side === KanteSpeechBubble.Side.Left ? _depth
        : side === KanteSpeechBubble.Side.Right ? Math.round(width) - _depth - _cardWidth : 0
    readonly property int _cardY: side === KanteSpeechBubble.Side.Top ? _depth : 0

    implicitWidth: _cardImplicitWidth + (_sideways ? _depth : 0)
    implicitHeight: _cardImplicitHeight + (_sideways ? 0 : _depth)

    // The tail as [along the edge, away from the card].
    function _profile() {
        const s = _step
        if (_stepped) {
            return [[0, 0], [0, s], [s, s], [s, 2 * s], [3 * s, 2 * s], [3 * s, s], [4 * s, s], [4 * s, 0]]
        }
        return [[0, 0], [2 * s, _depth], [4 * s, 0]]
    }

    // The card's outline, clockwise, with the tail between the two corners of its edge.
    function _outline() {
        const x = _cardX, y = _cardY, right = x + _cardWidth, bottom = y + _cardHeight
        const card = KanteOutline.points(_cardWidth, _cardHeight, 0, _cut, 0, KanteOutline.Stepped.All)
            .map(p => Qt.point(x + p.x, y + p.y))

        let onEdge, place
        switch (side) {
        case KanteSpeechBubble.Side.Left:
            onEdge = p => p.x === x
            place = t => Qt.point(x - t[1], y + _start + t[0])
            break
        case KanteSpeechBubble.Side.Right:
            onEdge = p => p.x === right
            place = t => Qt.point(right + t[1], y + _start + t[0])
            break
        case KanteSpeechBubble.Side.Top:
            onEdge = p => p.y === y
            place = t => Qt.point(x + _start + t[0], y - t[1])
            break
        default:
            onEdge = p => p.y === bottom
            place = t => Qt.point(x + _start + t[0], bottom + t[1])
        }

        const tail = _profile().map(place)
        // Clockwise runs down the right edge and along the top, back up the other two.
        if (side === KanteSpeechBubble.Side.Left || side === KanteSpeechBubble.Side.Bottom) {
            tail.reverse()
        }
        const after = card.findIndex((p, i) => i + 1 < card.length && onEdge(p) && onEdge(card[i + 1])) + 1
        return card.slice(0, after).concat(tail, card.slice(after))
    }

    Shape {
        anchors.fill: parent
        antialiasing: !bubble._stepped
        // As KanteCard: the software renderer would draw past the clip of a scroll area.
        layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software

        ShapePath {
            fillColor: bubble.color
            strokeWidth: -1
            PathPolyline { path: bubble._outline() }
        }
    }

    ColumnLayout {
        id: body
        x: bubble._cardX + bubble._padding
        y: bubble._cardY + bubble._padding
        width: bubble._cardWidth - 2 * bubble._padding
        spacing: KanteStyle.unit(4)
    }
}
