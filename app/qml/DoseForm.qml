import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// Says of one dose when it was taken, or that it was left out (Lastenheft LF-51). A time later
// than now is yesterday's; KanteTimeField has no day of its own.
RowLayout {
    id: form
    required property DoseChoice choice
    required property string medication
    // The dose of the plan as medications.today names it; empty: taken as needed.
    property string slot: ""

    spacing: Kirigami.Units.smallSpacing

    KanteTimeField {
        id: timeField
        hour: form.choice.hour
        minute: form.choice.minute
        onTimeEdited: (hour, minute) => {
            form.choice.hour = hour
            form.choice.minute = minute
        }
        // Material pads more than Kante counts on.
        Layout.preferredWidth: implicitWidth + Kirigami.Units.gridUnit
        Accessible.name: qsTr("Taken at")
    }
    KanteButton {
        Layout.fillWidth: true
        text: qsTr("Taken")
        emphasis: KanteButton.Emphasis.Primary
        enabled: timeField.hasTime && !timeField.invalid
        onClicked: {
            medications.takeAt(form.medication, form.slot, form.choice.hour, form.choice.minute)
            form.choice.close()
        }
    }
    KanteButton {
        visible: form.slot.length > 0
        text: qsTr("Skip")
        onClicked: {
            medications.skip(form.medication, form.slot)
            form.choice.close()
        }
    }
}
