import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// A side effect to note, or one noted to delete (Lastenheft LF-56): HealthLog cannot change one.
QQC2.ScrollView {
    id: form
    // Of sideEffects.rows; null: a new one.
    required property var effect
    signal done()

    readonly property bool isNew: effect === null
    // Said only once saving was tried: an empty form is no mistake.
    property string fault: ""

    contentWidth: availableWidth

    function save() {
        const chosen = symptomField.currentIndex < 0 ? EntryKind.OtherSymptom : sideEffects.symptoms[symptomField.currentIndex].value
        fault = time.complete ? sideEffects.fault(chosen, severityField.value, time.when(), noteField.text) : qsTr("The day is not a date.")
        if (fault.length === 0 && sideEffects.add(chosen, severityField.value, time.when(), noteField.text)) {
            done()
        }
    }
    Component.onCompleted: time.show(new Date())

    ColumnLayout {
        width: form.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            KanteToolButton {
                icon.name: "go-previous"
                text: qsTr("Back")
                display: QQC2.AbstractButton.IconOnly
                onClicked: form.done()
            }
            KanteHeading {
                Layout.fillWidth: true
                level: 4
                text: form.isNew ? qsTr("Note a side effect") : form.effect.symptom
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: form.isNew
            spacing: Kirigami.Units.largeSpacing

            KanteSectionLabel { text: qsTr("What you noticed") }
            KanteComboBox {
                id: symptomField
                objectName: "symptom"
                Layout.fillWidth: true
                model: sideEffects.symptoms.map(s => s.text)
                currentIndex: -1
                displayText: currentIndex < 0 ? qsTr("Choose") : currentText
                Accessible.name: qsTr("What you noticed")
            }
            KanteSectionLabel { text: qsTr("How strong") }
            KanteLevelPicker {
                id: severityField
                objectName: "severity"
                Layout.fillWidth: true
                count: sideEffects.severities.length - 1
                names: sideEffects.severities
                onPicked: level => value = level
            }
            KanteSectionLabel { text: qsTr("When") }
            WhenFields {
                id: time
                Layout.fillWidth: true
            }
            KanteSectionLabel { text: qsTr("Note") }
            KanteTextField {
                id: noteField
                objectName: "note"
                Layout.fillWidth: true
                maximumLength: sideEffects.longestNote
                placeholderText: qsTr("Optional")
                Accessible.name: qsTr("Note")
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                visible: form.fault.length > 0
                text: form.fault
            }
            KanteButton {
                objectName: "saveEffect"
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                text: qsTr("Save")
                emphasis: KanteButton.Emphasis.Primary
                onClicked: form.save()
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            visible: !form.isNew
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: form.isNew ? "" : [form.effect.severity + " · " + form.effect.when, form.effect.note].filter(part => part.length > 0).join("\n\n")
        }
        KanteButton {
            objectName: "removeEffect"
            Layout.fillWidth: true
            visible: !form.isNew
            text: qsTr("Delete")
            onClicked: {
                sideEffects.remove(form.effect.id)
                form.done()
            }
        }
    }
}
