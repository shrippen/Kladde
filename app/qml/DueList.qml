import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// What is due or was missed (Lastenheft LF-40): today's doses by time, below them the measurements
// and check-ups HealthLog reminds of.
ColumnLayout {
    id: due
    readonly property DoseChoice choice: DoseChoice {}
    // The reminder whose further answers show, by its id; empty: none.
    property string reminder: ""
    signal enter(int kind)

    // Else "nothing here" would read as "nothing due".
    readonly property bool unsure: !medications.loading && !medications.known
                                   && (medications.list.length > 0 || medications.error.length > 0)

    // Due, but not in HealthLog's daily plan.
    readonly property bool outside: medications.known && medications.outside.length > 0

    readonly property bool dosesShown: medications.available && (medications.due.length > 0 || outside || unsure)
    visible: dosesShown || reminders.due.length > 0 || !reminders.known
    spacing: Kirigami.Units.smallSpacing

    // Closes what is open below a row; false: nothing was.
    function close() {
        const was = reminder.length > 0
        reminder = ""
        return choice.close() || was
    }

    KanteSectionLabel { text: qsTr("Due") }
    QQC2.Label {
        Layout.fillWidth: true
        visible: due.dosesShown && due.unsure
        wrapMode: Text.Wrap
        color: KanteStyle.mutedTextColor
        text: qsTr("Kladde does not have all of today's doses.")
    }
    Repeater {
        model: due.dosesShown ? medications.due : []

        DoseRow {
            Layout.fillWidth: true
            choice: due.choice
        }
    }
    QQC2.Label {
        objectName: "outside"
        Layout.fillWidth: true
        visible: due.dosesShown && due.outside
        wrapMode: Text.Wrap
        color: KanteStyle.mutedTextColor
        text: qsTr("Outside the daily plan, due by today: %1. See Medication.").arg(medications.outside.join(", "))
    }
    QQC2.Label {
        Layout.fillWidth: true
        visible: !reminders.known || reminders.asOf.length > 0 && reminders.due.length > 0
        wrapMode: Text.Wrap
        color: KanteStyle.mutedTextColor
        text: reminders.known ? qsTr("Measurements as of %1, there is no newer answer from HealthLog.").arg(reminders.asOf)
                              : qsTr("Kladde could not ask HealthLog which measurements are due.")
    }
    Repeater {
        model: reminders.due

        ReminderRow {
            Layout.fillWidth: true
            open: due.reminder === modelData.id
            onToggled: due.reminder = open ? "" : modelData.id
            onEnter: kind => due.enter(kind)
        }
    }
}
