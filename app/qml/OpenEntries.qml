import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// What the user entered and HealthLog does not have yet (Lastenheft LF-25): why it is still
// here, and the way to take it back or, after a no, to send it again.
ColumnLayout {
    id: list
    required property KindWords words

    visible: entry.open.length > 0 || entry.warning.length > 0
    spacing: Kirigami.Units.smallSpacing

    function title(item) {
        if (item.medication !== undefined) {
            return item.medication + ": " + item.change
        }
        const text = item.dose !== undefined ? (item.skipped ? qsTr("%1: skipped").arg(item.dose) : qsTr("%1: taken").arg(item.dose))
            : words.of(item.kind).label + ": " + words.value(item.kind, item.value)
        switch (item.what) {
        case Entry.Change:
            return qsTr("Change to %1").arg(text)
        case Entry.Deletion:
            return qsTr("Delete %1").arg(text)
        case Entry.Restoration:
            return qsTr("Bring back %1").arg(text)
        }
        return text
    }

    function status(item) {
        if (item.takingBack && item.state !== Entry.Foreign) {
            // Too late for HealthLog to say which one it is.
            if (item.state === Entry.Unsure) {
                return qsTr("Not taken back in time: HealthLog may have it. Delete it there.")
            }
            return item.state === Entry.Refused
                ? qsTr("Not taken back: %1 Look for it in HealthLog.").arg(item.note)
                : qsTr("Is taken back as soon as HealthLog answers. It may have arrived already.")
        }
        switch (item.state) {
        case Entry.Sending:
            return qsTr("Being sent …")
        case Entry.Refused:
            return qsTr("Not accepted: %1").arg(item.note)
        case Entry.Foreign:
            return qsTr("Entered in another account.")
        case Entry.Unassigned:
            return qsTr("Entered before Kladde knew the account. Send it to the one signed in now?")
        case Entry.Unsure:
            return qsTr("HealthLog may have it already, its answer got lost. Look there: send it again only if it is missing.")
        case Entry.Old:
            if (item.reminder) {
                return qsTr("Said a while ago. HealthLog may have it already, and counts from the moment it arrives. Send it only if that is still right.")
            }
            return qsTr("Counted a while ago. Send it only if no dose was taken since, else count again.")
        }
        const why = item.note.length > 0 ? qsTr("Waits: %1").arg(item.note) : qsTr("Waits for the server.")
        if (item.certain) {
            return why
        }
        return why + " " + (item.undoneThere ? qsTr("It may have arrived already; taking it back deletes it there too.")
                                             : qsTr("It may have arrived already; taking it back here does not undo it there."))
    }

    KanteSectionLabel {
        visible: entry.open.length > 0
        text: qsTr("Not in HealthLog yet")
    }
    Kirigami.InlineMessage {
        Layout.fillWidth: true
        type: Kirigami.MessageType.Warning
        visible: entry.warning.length > 0
        text: entry.warning
        actions: Kirigami.Action {
            visible: entry.lost
            text: qsTr("Delete the earlier entries")
            onTriggered: entry.discardLost()
        }
    }
    // The user says whether it goes.
    function decides(state) {
        return state === Entry.Refused || state === Entry.Unassigned || state === Entry.Unsure || state === Entry.Old
    }

    Repeater {
        model: entry.open

        KanteListRow {
            id: row
            required property var modelData
            Layout.fillWidth: true
            text: list.title(modelData)
            subtitle: modelData.at.toLocaleString(Qt.locale(), Locale.ShortFormat) + " · " + list.status(modelData)
            overflow: KanteListRow.Overflow.Wrap
            minTextWidth: Kirigami.Units.gridUnit * 12
            focusOnClick: false
            trailing: Row {
                KanteToolButton {
                    icon.name: "view-refresh"
                    text: row.modelData.state === Entry.Unassigned ? qsTr("Send") : qsTr("Send again")
                    display: QQC2.AbstractButton.IconOnly
                    visible: list.decides(row.modelData.state) && !row.modelData.takingBack
                    onClicked: entry.retry(row.modelData.id)
                }
                KanteToolButton {
                    icon.name: "edit-delete"
                    text: row.modelData.takingBack ? qsTr("Remove only here")
                        : row.modelData.state === Entry.Waiting ? qsTr("Take back") : qsTr("Discard")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: row.modelData.state !== Entry.Sending
                    onClicked: entry.discard(row.modelData.id)
                }
            }
        }
    }
}
