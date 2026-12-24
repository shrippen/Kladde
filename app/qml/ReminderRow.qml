import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A row of reminders.due: a tap for the usual answer, a value to enter or done; everything else
// below the row (Lastenheft LF-40).
ColumnLayout {
    id: row
    required property var modelData
    // Whether what is below the row shows.
    property bool open: false
    signal toggled()
    signal enter(int kind)

    readonly property bool measured: modelData.kind >= 0

    KanteListRow {
        Layout.fillWidth: true
        text: row.modelData.label
        subtitle: qsTr("due %1").arg(row.modelData.when)
        overflow: KanteListRow.Overflow.Wrap
        focusOnClick: false
        onClicked: row.toggled()
        trailing: KanteToolButton {
            objectName: "answer"
            icon.name: row.measured ? "list-add" : "checkmark"
            text: row.measured ? qsTr("Enter a value") : qsTr("Done")
            display: QQC2.AbstractButton.IconOnly
            onClicked: row.measured ? row.enter(row.modelData.kind) : reminders.done(row.modelData.id)
        }
    }
    Flow {
        objectName: "more"
        Layout.fillWidth: true
        visible: row.open
        spacing: Kirigami.Units.smallSpacing

        KanteButton {
            visible: row.measured
            text: qsTr("Done")
            onClicked: reminders.done(row.modelData.id)
        }
        KanteButton {
            text: qsTr("Tomorrow")
            onClicked: reminders.later(row.modelData.id, 1)
        }
        KanteButton {
            text: qsTr("In a week")
            onClicked: reminders.later(row.modelData.id, 7)
        }
        KanteButton {
            text: qsTr("Skip")
            onClicked: reminders.skip(row.modelData.id)
        }
    }
}
