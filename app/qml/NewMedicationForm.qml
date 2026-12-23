import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A new medication (Lastenheft LF-54): its name and dose, how often and when it is taken, and
// from when until when.
QQC2.ScrollView {
    id: form
    signal done()

    // Said only once saving was tried: an empty form is no mistake.
    property bool tried: false
    readonly property var entered: Object.assign({
        name: nameField.text, amount: doseField.text, firstDay: firstField.date, lastDay: lastField.date
    }, plan.entered)
    readonly property string fault: firstField.invalid || lastField.invalid ? qsTr("One of the days is not a date.")
        : plan.fault.length > 0 ? plan.fault : medications.addFault(entered)

    contentWidth: availableWidth

    function save() {
        firstField.commit()
        lastField.commit()
        plan.commit()
        tried = true
        if (fault.length === 0 && medications.add(entered)) {
            done()
        }
    }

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
                text: qsTr("Add a medication")
            }
        }
        KanteSectionLabel { text: qsTr("Name") }
        KanteTextField {
            id: nameField
            objectName: "name"
            Layout.fillWidth: true
            maximumLength: 100 // HealthLog's limits, here and below
            Accessible.name: qsTr("Name")
        }
        KanteSectionLabel { text: qsTr("Dose") }
        KanteTextField {
            id: doseField
            objectName: "dose"
            Layout.fillWidth: true
            maximumLength: 50
            placeholderText: qsTr("5 mg")
            Accessible.name: qsTr("Dose")
        }

        PlanFields {
            id: plan
            objectName: "plan"
            Layout.fillWidth: true
        }

        KanteSectionLabel { text: qsTr("First day") }
        KanteDateField {
            id: firstField
            objectName: "firstDay"
            Layout.fillWidth: true
            Accessible.name: qsTr("First day")
            Component.onCompleted: {
                const now = new Date()
                date = new Date(now.getFullYear(), now.getMonth(), now.getDate())
            }
        }
        KanteSectionLabel { text: qsTr("Last day") }
        KanteDateField {
            id: lastField
            objectName: "lastDay"
            Layout.fillWidth: true
            Accessible.name: qsTr("Last day")
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("Empty: no end. Its supply is added once it is in HealthLog; category and a dose of its own for a time are set there.")
        }
        Kirigami.InlineMessage {
            objectName: "fault"
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: form.tried && form.fault.length > 0
            text: form.fault
        }
        KanteButton {
            objectName: "save"
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            text: qsTr("Add")
            emphasis: KanteButton.Emphasis.Primary
            onClicked: form.save()
        }
    }
}
