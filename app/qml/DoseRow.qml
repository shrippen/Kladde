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
    readonly property DoseWords words: DoseWords {}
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
    function under(dose) {
        return [dose.amount, dose.day, words.taken(dose.taken, dose.late), dose.waits ? qsTr("waits") : ""].filter(part => part.length > 0).join(" · ")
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
                text: row.words.word(row.modelData.state)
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
