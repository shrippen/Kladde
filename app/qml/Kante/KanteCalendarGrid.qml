import QtQuick
import "."

/**
 * A month as a grid, Monday first. Today = yellow frame, holiday = orange bar,
 * absence = cyan bar, both = split, weekend = sunken, selected = cyan tint and frame.
 * `holidays` and `absences` are lists of day numbers; `dayClicked(day)` on a tap.
 * `dots` marks what is on a day: day number -> list of tones, up to three square dots
 * in the cell's top right ("muted", "accent", "negative", "warning", "positive", "focus").
 * `rangeFrom`..`rangeTo` (day numbers, 0 = none) tint a stretch of days, such as those a
 * view shows.
 * With `sweepable` a drag over days picks a stretch: they are tinted meanwhile, and
 * `daysSwept(from, to)` comes on release, the earlier day first. A plain tap stays a tap,
 * and a finger still scrolls the page.
 */
Item {
    id: cal

    property int year: new Date().getFullYear()
    property int month: new Date().getMonth() + 1
    /** Day number of today in this month, or 0. */
    property int today: (new Date().getFullYear() === year && new Date().getMonth() + 1 === month) ? new Date().getDate() : 0
    property var holidays: []
    property var absences: []
    property int selectedDay: 0
    property var dayNames: [qsTr("MO"), qsTr("TU"), qsTr("WE"), qsTr("TH"), qsTr("FR"), qsTr("SA"), qsTr("SU")]
    property var dots: ({})
    property int rangeFrom: 0
    property int rangeTo: 0
    /** Whether a drag over the days picks a stretch of them. */
    property bool sweepable: false
    signal dayClicked(int day)
    signal daysSwept(int from, int to)

    // The day a running sweep began on and the one it is over; 0 without.
    property int _sweepStart: 0
    property int _sweepEnd: 0
    readonly property int _sweepFrom: Math.min(_sweepStart, _sweepEnd)
    readonly property int _sweepTo: Math.max(_sweepStart, _sweepEnd)

    // Its days are those of the month it began in; switched off, it is over.
    onYearChanged: _endSweep()
    onMonthChanged: _endSweep()
    onSweepableChanged: _endSweep()

    function _endSweep() {
        _sweepStart = 0
        _sweepEnd = 0
    }

    // The day at a point of the grid of cells; beside the month its first or last day.
    function _dayAt(x, y) {
        const column = Math.max(0, Math.min(6, Math.floor(x / (width / 7))))
        const rowHeight = (width - 12) / 7 * 0.85 + grid.spacing
        const row = Math.max(0, Math.floor(y / rowHeight))
        return Math.max(1, Math.min(days, row * 7 + column - offset + 1))
    }

    /** Colours of a day's dots, at most three. */
    function dotColors(day) {
        const tones = (dots && dots[day]) || []
        const roles = {
            muted: KanteStyle.mutedTextColor,
            accent: KanteStyle.accentColor,
            negative: KanteStyle.negativeTextColor,
            warning: KanteStyle.warningColor,
            positive: KanteStyle.positiveTextColor,
            focus: KanteStyle.focusColor
        }
        const out = []
        for (let i = 0; i < tones.length && out.length < 3; ++i) {
            if (roles[tones[i]] !== undefined) {
                out.push(roles[tones[i]])
            }
        }
        return out
    }

    // The cells' font, once: a font per cell was a fifth of the grid's creation.
    readonly property font dayFont: KanteStyle.monoFont(KanteStyle.labelFont().pointSize, false)
    readonly property int offset: (new Date(year, month - 1, 1).getDay() + 6) % 7
    readonly property int days: new Date(year, month, 0).getDate()

    implicitWidth: KanteStyle.unit(300)
    implicitHeight: header.height + grid.implicitHeight

    Row {
        id: header
        width: parent.width
        Repeater {
            model: cal.dayNames
            delegate: KanteText {
                required property string modelData
                width: cal.width / 7
                horizontalAlignment: Text.AlignHCenter
                bottomPadding: KanteStyle.unit(4)
                text: modelData
                color: KanteStyle.mutedTextColor
                font: KanteStyle.monoFont(KanteStyle.labelFont().pointSize * 0.85, false)
            }
        }
    }

    Grid {
        id: grid
        y: header.height
        columns: 7
        spacing: 2

        DragHandler {
            enabled: cal.sweepable
            target: null
            // Not by finger: there a drag scrolls the page.
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
            onActiveChanged: {
                if (active) {
                    const from = centroid.pressPosition
                    cal._sweepStart = cal._dayAt(from.x, from.y)
                    cal._sweepEnd = cal._dayAt(centroid.position.x, centroid.position.y)
                }
            }
            // Only letting go picks the days: not another handler taking over, nor the window
            // losing the focus, which ungrabs as well.
            onGrabChanged: (transition, point) => {
                if (active) {
                    return
                }
                const [first, last] = [cal._sweepFrom, cal._sweepTo]
                cal._endSweep()
                if (first > 0 && transition === PointerDevice.UngrabExclusive && point.state === EventPoint.Released) {
                    cal.daysSwept(first, last)
                }
            }
            onCentroidChanged: {
                if (active && cal._sweepStart > 0) {
                    cal._sweepEnd = cal._dayAt(centroid.position.x, centroid.position.y)
                }
            }
        }

        Repeater {
            model: cal.offset + cal.days
            delegate: Item {
                id: cell
                objectName: "calendarCell" + index
                required property int index
                readonly property int day: index - cal.offset + 1
                readonly property bool real: day >= 1
                readonly property bool weekend: (index % 7) >= 5
                readonly property bool holiday: real && cal.holidays.indexOf(day) >= 0
                readonly property bool absent: real && cal.absences.indexOf(day) >= 0
                readonly property bool swept: real && cal._sweepFrom > 0 && day >= cal._sweepFrom && day <= cal._sweepTo
                readonly property bool inRange: swept || (real && cal.rangeFrom > 0 && day >= cal.rangeFrom && day <= cal.rangeTo)
                width: (cal.width - 12) / 7
                height: width * 0.85

                Rectangle {
                    anchors.fill: parent
                    visible: cell.real
                    color: cal.selectedDay === cell.day ? KanteStyle.selectionColor
                        : (cell.inRange ? KanteStyle.tint1Color
                        : (cell.weekend ? KanteStyle.sunkenColor : KanteStyle.cardColor))
                }
                Rectangle {
                    anchors.fill: parent
                    visible: cell.real && (cal.today === cell.day || cal.selectedDay === cell.day)
                    color: "transparent"
                    border.width: 2
                    border.color: cal.today === cell.day ? KanteStyle.accentColor : KanteStyle.focusColor
                }
                KanteText {
                    visible: cell.real
                    x: KanteStyle.unit(5)
                    y: KanteStyle.unit(3)
                    text: cell.day
                    color: cal.today === cell.day ? KanteStyle.strongTextColor : (cell.weekend ? KanteStyle.disabledTextColor : KanteStyle.mutedTextColor)
                    font: cal.dayFont
                }
                // Dots and bars are built only on the days that have them (most have neither).
                Loader {
                    active: cell.real && cal.dotColors(cell.day).length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: KanteStyle.unit(5)
                    y: KanteStyle.unit(5)
                    sourceComponent: Row {
                        spacing: KanteStyle.unit(2)
                        Repeater {
                            model: cal.dotColors(cell.day)
                            delegate: Rectangle {
                                required property color modelData
                                width: KanteStyle.unit(4)
                                height: width
                                color: modelData
                            }
                        }
                    }
                }
                Loader {
                    active: cell.holiday || cell.absent
                    x: KanteStyle.unit(5)
                    width: parent.width - KanteStyle.unit(10)
                    y: parent.height - KanteStyle.unit(9)
                    height: KanteStyle.unit(4)
                    sourceComponent: Row {
                        Rectangle {
                            visible: cell.holiday
                            width: cell.holiday && cell.absent ? parent.width / 2 : parent.width
                            height: parent.height
                            color: KanteStyle.warningColor
                        }
                        Rectangle {
                            visible: cell.absent
                            width: cell.holiday && cell.absent ? parent.width / 2 : parent.width
                            height: parent.height
                            color: KanteStyle.focusColor
                        }
                    }
                }
                TapHandler { enabled: cell.real; onTapped: cal.dayClicked(cell.day) }
            }
        }
    }
}
