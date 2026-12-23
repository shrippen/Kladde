import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A day and a time of day, for something that has happened.
RowLayout {
    id: fields
    readonly property bool complete: dateField.date !== null
    signal edited()

    function show(at) {
        // The day alone: the field takes a time of day in it for a change on leaving.
        dateField.date = new Date(at.getFullYear(), at.getMonth(), at.getDate())
        timeField.hour = at.getHours()
        timeField.minute = at.getMinutes()
    }
    function when() {
        const d = dateField.date || new Date()
        return new Date(d.getFullYear(), d.getMonth(), d.getDate(),
                        Math.max(0, timeField.hour), Math.max(0, timeField.minute))
    }

    KanteDateField {
        id: dateField
        Layout.fillWidth: true
        Accessible.name: qsTr("Date")
        onDateEdited: fields.edited()
    }
    KanteTimeField {
        id: timeField
        // Material pads more than Kante counts on.
        Layout.preferredWidth: implicitWidth + Kirigami.Units.gridUnit
        Accessible.name: qsTr("Time")
        onTimeEdited: fields.edited()
    }
}
