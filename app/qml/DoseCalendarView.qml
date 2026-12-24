import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// The doses of a medication on a month's page (Lastenheft LF-56): a dot for how they stand, and
// the doses of the day tapped below.
QQC2.ScrollView {
    id: view
    signal done()

    readonly property DoseWords words: DoseWords {}
    // Overdue: taken after its time.
    readonly property var looks: [
        { state: EntryKind.Taken, tone: "positive", color: KanteStyle.positiveTextColor, text: words.word(EntryKind.Taken) },
        { state: EntryKind.Overdue, tone: "warning", color: KanteStyle.warningColor, text: qsTr("taken late") },
        { state: EntryKind.Skipped, tone: "muted", color: KanteStyle.mutedTextColor, text: words.word(EntryKind.Skipped) },
        { state: EntryKind.Missed, tone: "negative", color: KanteStyle.negativeTextColor, text: words.word(EntryKind.Missed) },
        { state: EntryKind.Unsure, tone: "focus", color: KanteStyle.focusColor, text: words.word(EntryKind.Unsure) }
    ]
    readonly property var dots: {
        const out = {}
        for (const day in doseCalendar.marks) {
            out[day] = doseCalendar.marks[day].map(state => looks.find(l => l.state === state).tone)
        }
        return out
    }

    contentWidth: availableWidth

    ColumnLayout {
        width: view.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            KanteToolButton {
                icon.name: "go-previous"
                text: qsTr("Back")
                display: QQC2.AbstractButton.IconOnly
                onClicked: view.done()
            }
            KanteHeading {
                Layout.fillWidth: true
                level: 4
                text: qsTr("Calendar")
            }
        }
        MonthGrid {
            Layout.fillWidth: true
            pages: doseCalendar
            dots: view.dots
            legend: view.looks
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: doseCalendar.day > 0 && doseCalendar.rows.length === 0 && !doseCalendar.loading && doseCalendar.error.length === 0
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: qsTr("No dose on this day.")
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            spacing: 0
            Repeater {
                model: doseCalendar.rows
                KanteListRow {
                    required property var modelData
                    Layout.fillWidth: true
                    leadingText: modelData.time
                    text: modelData.open ? qsTr("open") : view.words.word(modelData.state)
                    subtitle: [modelData.planned ? "" : qsTr("beside the plan"), view.words.taken(modelData.taken, modelData.late),
                               modelData.waits ? qsTr("waits") : ""].filter(part => part.length > 0).join(" · ")
                    overflow: KanteListRow.Overflow.Wrap
                    focusOnClick: false
                }
            }
        }
    }
}
