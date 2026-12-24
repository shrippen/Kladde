import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A month of days to page through and choose from: what the dose calendar and the one of the
// trainings share.
ColumnLayout {
    id: grid

    // The object behind it: year, month, title, day, today, hasNext, error; previous(), next(), choose().
    required property var pages
    // By day of the month: the tones of its dots.
    property var dots: ({})
    property alias legend: legend.model

    spacing: Kirigami.Units.largeSpacing

    RowLayout {
        Layout.fillWidth: true
        KanteToolButton {
            objectName: "previousMonth"
            icon.name: "go-previous"
            text: qsTr("Month before")
            display: QQC2.AbstractButton.IconOnly
            onClicked: grid.pages.previous()
        }
        QQC2.Label {
            objectName: "month"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: grid.pages.title
        }
        KanteToolButton {
            objectName: "nextMonth"
            icon.name: "go-next"
            text: qsTr("Month after")
            display: QQC2.AbstractButton.IconOnly
            enabled: grid.pages.hasNext
            onClicked: grid.pages.next()
        }
    }
    Kirigami.InlineMessage {
        Layout.fillWidth: true
        type: Kirigami.MessageType.Warning
        visible: grid.pages.error.length > 0
        text: grid.pages.error
    }
    KanteCalendarGrid {
        objectName: "days"
        Layout.fillWidth: true
        year: grid.pages.year
        month: grid.pages.month
        today: grid.pages.today
        selectedDay: grid.pages.day
        dayNames: [1, 2, 3, 4, 5, 6, 0].map(day => Qt.locale().dayName(day, Locale.ShortFormat))
        dots: grid.dots
        onDayClicked: day => grid.pages.choose(day)
    }
    KanteLegend {
        id: legend
        Layout.fillWidth: true
    }
    KanteLoader {
        Layout.alignment: Qt.AlignHCenter
        visible: grid.pages.loading
    }
    KanteSectionLabel {
        visible: grid.pages.day > 0
        text: new Date(grid.pages.year, grid.pages.month - 1, Math.max(1, grid.pages.day)).toLocaleDateString(Qt.locale(), Locale.LongFormat)
    }
}
