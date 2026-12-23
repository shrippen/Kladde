import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// A dose of medications.today or .due: how it stands, a tap to say it is taken now, and the form
// for everything else below the row (Lastenheft LF-51).
ColumnLayout {
    id: row
    required property var modelData
    required property DoseChoice choice

    readonly property string key: modelData.id + modelData.slot
    readonly property bool now: modelData.state === EntryKind.Due || modelData.state === EntryKind.Overdue

    function mark(state) {
        switch (state) {
        case EntryKind.Due: return KantePill.State.Review
        case EntryKind.Overdue: return KantePill.State.Locked
        case EntryKind.Taken: return KantePill.State.Done
        case EntryKind.Missed: return KantePill.State.Failed
        }
        return KantePill.State.Off
    }
    function word(state) {
        switch (state) {
        case EntryKind.Due: return qsTr("due")
        case EntryKind.Overdue: return qsTr("late")
        case EntryKind.Taken: return qsTr("taken")
        case EntryKind.Skipped: return qsTr("skipped")
        case EntryKind.Missed: return qsTr("missed")
        case EntryKind.Unsure: return qsTr("being corrected")
        }
        return qsTr("later")
    }
    function under(dose) {
        const taken = dose.taken.length === 0 ? "" : dose.late ? qsTr("taken late, %1").arg(dose.taken) : qsTr("taken %1").arg(dose.taken)
        return [dose.amount, dose.day, taken, dose.waits ? qsTr("waits") : ""].filter(part => part.length > 0).join(" · ")
    }

    KanteListRow {
        Layout.fillWidth: true
        leadingText: row.modelData.time
        text: row.modelData.name
        subtitle: row.under(row.modelData)
        overflow: KanteListRow.Overflow.Wrap
        focusOnClick: false
        onClicked: if (row.modelData.open) { row.choice.toggle(row.key) }
        trailing: Row {
            spacing: Kirigami.Units.smallSpacing
            KantePill {
                anchors.verticalCenter: parent.verticalCenter
                status: row.mark(row.modelData.state)
                text: row.word(row.modelData.state)
            }
            KanteToolButton {
                icon.name: "checkmark"
                text: qsTr("Taken now")
                display: QQC2.AbstractButton.IconOnly
                visible: row.now
                onClicked: medications.take(row.modelData.id, row.modelData.slot)
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: row.modelData.open && row.choice.key === row.key
        visible: active
        sourceComponent: DoseForm {
            choice: row.choice
            medication: row.modelData.id
            slot: row.modelData.slot
        }
    }
}
