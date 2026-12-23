import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// What is due or was missed today, by time (Lastenheft LF-40); so far doses only.
ColumnLayout {
    id: due
    readonly property DoseChoice choice: DoseChoice {}
    // Else "nothing here" would read as "nothing due".
    readonly property bool unsure: !medications.loading && !medications.known
                                   && (medications.list.length > 0 || medications.error.length > 0)

    visible: medications.available && (medications.due.length > 0 || unsure)
    spacing: Kirigami.Units.smallSpacing

    KanteSectionLabel { text: qsTr("Due") }
    QQC2.Label {
        Layout.fillWidth: true
        visible: due.unsure
        wrapMode: Text.Wrap
        color: KanteStyle.mutedTextColor
        text: qsTr("Kladde does not have all of today's doses.")
    }
    Repeater {
        model: medications.due

        DoseRow {
            Layout.fillWidth: true
            choice: due.choice
        }
    }
}
