import QtQuick
import "."

/**
 * Pixel sprite (Kante 1.86, from Kaiwa): a small drawing of square dots, such as a lantern or a
 * letter. The app takes the colours from `KanteStyle`, so the drawing follows the style.
 *
 *   rows       one string per row, one letter per dot, "." empty: ["a.a", ".b."]
 *   colors     letter → colour: { a: KanteStyle.accentColor, b: KanteStyle.textColor };
 *              a letter without one stays empty
 *   dot        size of a dot in px; whole, so the edges stay crisp
 *   reading    what a screen reader hears; empty: decoration, ignored
 */
Item {
    id: sprite

    property var rows: []
    property var colors: ({})
    property int dot: KanteStyle.unit(3)
    property string reading: ""

    // One rectangle per run of a letter keeps the node count low: "aa.b" is two.
    readonly property var _runs: {
        const all = []
        rows.forEach((row, y) => {
            // QML's JavaScript has no matchAll.
            const run = /([^.])\1*/g
            for (let hit = run.exec(row); hit; hit = run.exec(row)) {
                all.push({ x: hit.index, y: y, length: hit[0].length, key: hit[1] })
            }
        })
        return all
    }

    implicitWidth: rows.reduce((widest, row) => Math.max(widest, row.length), 0) * dot
    implicitHeight: rows.length * dot

    Accessible.ignored: reading === ""
    Accessible.role: Accessible.Graphic
    Accessible.name: reading

    Repeater {
        model: sprite._runs
        delegate: Rectangle {
            required property var modelData
            x: modelData.x * sprite.dot
            y: modelData.y * sprite.dot
            width: modelData.length * sprite.dot
            height: sprite.dot
            color: sprite.colors[modelData.key] ?? "transparent"
        }
    }
}
