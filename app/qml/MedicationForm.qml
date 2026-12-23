import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A medication in HealthLog (Lastenheft LF-54): its name and dose, its plan, until when it is
// taken, and a pause.
QQC2.ScrollView {
    id: form
    // Its id.
    required property string medication
    signal done()

    // It can go from the list while the form is open.
    readonly property var about: medications.list.find(m => m.id === medication) ?? null
    // What was typed, and nothing else: the rest stays as HealthLog has it. The plan goes whole.
    property var edits: ({})
    readonly property var wanted: planFields.touched ? Object.assign({}, edits, { plan: planFields.entered, planWas: planFields.loaded }) : edits
    readonly property bool touched: Object.keys(wanted).length > 0
    // Asked anew with every edit and every answer.
    readonly property string fault: dayField.invalid ? qsTr("The last day is not a date.")
        : about === null ? qsTr("This medication is no longer in HealthLog.")
        : planFields.fault.length > 0 ? planFields.fault : medications.editFault(medication, wanted)

    contentWidth: availableWidth

    function put(key, value) {
        const next = Object.assign({}, edits)
        next[key] = value
        edits = next
    }
    // A date still being typed counts too: the field tells it only when it is left.
    function save() {
        dayField.commit()
        planFields.commit()
        if (fault.length === 0 && medications.edit(medication, wanted)) {
            done()
        }
    }
    function switchRun() {
        dayField.commit()
        planFields.commit()
        if (touched || planFields.fault.length > 0 || dayField.invalid) {
            return
        }
        if (about.paused) {
            medications.resume(medication)
        } else {
            medications.pause(medication)
        }
        done()
    }
    Component.onCompleted: {
        if (about) {
            nameField.text = about.name
            doseField.text = about.amount
            dayField.date = about.lastDay ?? null
            if (about.plan) {
                planFields.load(about.plan)
            }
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
                text: qsTr("Change the medication")
            }
        }
        KanteSectionLabel { text: qsTr("Name") }
        KanteTextField {
            id: nameField
            objectName: "name"
            Layout.fillWidth: true
            maximumLength: 100 // HealthLog's limits, here and below
            Accessible.name: qsTr("Name")
            onTextEdited: form.put("name", text)
        }
        KanteSectionLabel { text: qsTr("Dose") }
        KanteTextField {
            id: doseField
            Layout.fillWidth: true
            maximumLength: 50
            Accessible.name: qsTr("Dose")
            onTextEdited: form.put("amount", text)
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: form.about !== null && form.about.ownDoses
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("Some of its times have a dose of their own in HealthLog. It stays, and HealthLog's reminder names it.")
        }
        PlanFields {
            id: planFields
            objectName: "plan"
            Layout.fillWidth: true
            visible: form.about !== null && !!form.about.plan && !form.about.ended
        }
        QQC2.Label {
            objectName: "planNote"
            Layout.fillWidth: true
            visible: form.about !== null && !form.about.ended
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: !planFields.visible ? qsTr("When it is taken is changed in HealthLog: this form cannot hold its plan.")
                : form.about.since.length > 0 ? qsTr("A new plan counts as soon as HealthLog has it, the days before keep theirs. Its first day is %1.").arg(form.about.since)
                : qsTr("A new plan counts as soon as HealthLog has it, the days before keep theirs.")
        }
        KanteSectionLabel {
            visible: dayField.visible
            text: qsTr("Last day")
        }
        KanteDateField {
            id: dayField
            objectName: "lastDay"
            Layout.fillWidth: true
            // HealthLog ends a single dose by itself; one that has ended starts anew there.
            visible: form.about !== null && !form.about.once && !form.about.ended
            Accessible.name: qsTr("Last day")
            onDateEdited: date => form.put("lastDay", date)
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: dayField.visible
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("Its doses still count on that day, none after it. Empty: no end.")
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: form.fault.length > 0
            text: form.fault
        }
        KanteButton {
            objectName: "save"
            Layout.fillWidth: true
            text: qsTr("Save")
            emphasis: KanteButton.Emphasis.Primary
            // Also with a fault: a date put right shows only once the field is asked again.
            enabled: form.about !== null
            onClicked: form.save()
        }
        KanteButton {
            objectName: "pause"
            Layout.fillWidth: true
            visible: form.about !== null && !form.about.ended
            // What was typed would be lost with it: saved first.
            enabled: !form.touched
            text: form.about !== null && form.about.paused ? qsTr("Resume") : qsTr("Pause")
            onClicked: form.switchRun()
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: form.about !== null && form.about.ended ? qsTr("Its course has ended. A new one is started in HealthLog.")
                : qsTr("Paused, no dose is due until it goes on.")
        }
    }
}
