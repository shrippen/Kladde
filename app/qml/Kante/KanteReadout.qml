import QtQuick
import "."

/**
 * The read-out box of the charts and the week timeline: ground, border and padding around
 * its lines, top to bottom. `Caption` names the point, `Line` is a colour square and a value.
 * Content and position are the caller's.
 *
 *   ┌───────────┐
 *   │ MO        │  Caption
 *   │ ■ Ops 2 h │  Line
 *   └───────────┘
 */
Rectangle {
    default property alias lines: column.data

    component Caption: KanteText {
        color: KanteStyle.mutedTextColor
        font: KanteStyle.monoFont(KanteStyle.labelFont().pointSize * 0.85, false)
    }

    // The value keeps a text colour: a series colour can be unreadable on the box.
    component Line: Row {
        id: line
        property color swatch
        property string value: ""
        property color valueColor: KanteStyle.strongTextColor
        property font valueFont: KanteStyle.monoFont(KanteStyle.labelFont().pointSize, true)
        spacing: KanteStyle.unit(5)

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: KanteStyle.unit(8)
            height: width
            color: line.swatch
        }
        KanteText {
            text: line.value
            color: line.valueColor
            font: line.valueFont
        }
    }

    implicitWidth: column.implicitWidth + KanteStyle.unit(16)
    implicitHeight: column.implicitHeight + KanteStyle.unit(10)
    color: Qt.alpha(KanteStyle.dialogColor, 0.92)
    border.width: 1
    border.color: KanteStyle.frameColor

    Column {
        id: column
        x: KanteStyle.unit(8)
        y: KanteStyle.unit(5)
    }
}
