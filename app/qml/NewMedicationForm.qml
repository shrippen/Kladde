import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// A new medication (Lastenheft LF-54): its name and dose, how often and when it is taken, and
// from when until when.
QQC2.ScrollView {
    id: form
    signal done()

    // HealthLog's limits.
    readonly property int mostTimes: 8
    readonly property int mostWeeks: 52
    readonly property int mostDays: 365

    readonly property var rhythms: [
        { value: EntryKind.Daily, text: qsTr("Every day") },
        { value: EntryKind.Weekly, text: qsTr("On certain weekdays") },
        { value: EntryKind.Spaced, text: qsTr("Some days after the last dose") },
        { value: EntryKind.Cyclic, text: qsTr("In weeks with and without") },
        { value: EntryKind.AsNeeded, text: qsTr("As needed") }
    ]
    property int rhythm: EntryKind.Daily
    // Monday is 1.
    property var days: []
    // "08:00"; empty: none is given.
    property var times: ["08:00"]
    // Said only once saving was tried: an empty form is no mistake.
    property bool tried: false
    // As of the last look at the fields.
    property bool readable: true
    onRhythmChanged: readable = true
    readonly property var entered: ({
        name: nameField.text, amount: doseField.text, rhythm: rhythm, days: days, times: times,
        everyWeeks: everyWeeks.value, spacing: gap.value, weeksOn: weeksOn.value, weeksOff: weeksOff.value,
        firstDay: firstField.date, lastDay: lastField.date
    })
    readonly property string fault: firstField.invalid || lastField.invalid ? qsTr("One of the days is not a date.")
        : !readable ? qsTr("One of the times is not a time.") : medications.addFault(entered)

    contentWidth: availableWidth

    function clock(hour, minute) {
        return hour < 0 ? "" : String(hour).padStart(2, "0") + ":" + String(minute).padStart(2, "0")
    }
    function putTime(index, text) {
        readable = true
        times = times.map((t, i) => i === index ? text : t)
    }
    function toggleDay(day) {
        days = days.indexOf(day) < 0 ? days.concat([day]) : days.filter(d => d !== day)
    }
    // What is still being typed counts too: the fields tell it only when they are left.
    function commitTimes() {
        let all = true
        for (let i = 0; i < timeFields.count; ++i) {
            const field = timeFields.itemAt(i).field
            field.commit()
            all = all && !field.invalid
        }
        // As needed there are none to see.
        readable = all || rhythm === EntryKind.AsNeeded
    }
    // The fields are made anew with their number: one that cannot be read stays until it can.
    function resize(to) {
        commitTimes()
        if (readable) {
            times = to > times.length ? times.concat([""]) : times.slice(0, to)
        }
    }
    function save() {
        firstField.commit()
        lastField.commit()
        commitTimes()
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

        KanteSectionLabel { text: qsTr("How often") }
        KanteComboBox {
            objectName: "rhythm"
            Layout.fillWidth: true
            model: form.rhythms.map(r => r.text)
            currentIndex: form.rhythms.findIndex(r => r.value === form.rhythm)
            Accessible.name: qsTr("How often")
            onActivated: index => form.rhythm = form.rhythms[index].value
        }
        Flow {
            Layout.fillWidth: true
            visible: form.rhythm === EntryKind.Weekly
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: 7
                KanteChip {
                    required property int index
                    readonly property int day: index + 1
                    text: Qt.locale().standaloneDayName(day % 7, Locale.ShortFormat)
                    choice: true
                    checkable: true
                    checked: form.days.indexOf(day) >= 0
                    onClicked: form.toggleDay(day)
                }
            }
        }
        KanteSettingRow {
            Layout.fillWidth: true
            visible: form.rhythm === EntryKind.Weekly
            title: qsTr("Every how many weeks")
            hint: qsTr("Counted from the week of the first day.")
            KanteSpinBox {
                id: everyWeeks
                from: 1
                to: form.mostWeeks
                value: 1
                Accessible.name: qsTr("Every how many weeks")
            }
        }
        KanteSettingRow {
            Layout.fillWidth: true
            visible: form.rhythm === EntryKind.Spaced
            title: qsTr("Days after the last dose")
            hint: qsTr("Taken late, the next one moves too. HealthLog's daily plan leaves such doses out: Kladde only names them, they are recorded in HealthLog.")
            KanteSpinBox {
                id: gap
                from: 1
                to: form.mostDays
                value: 2
                editable: true
                Accessible.name: qsTr("Days after the last dose")
            }
        }
        KanteSettingRow {
            Layout.fillWidth: true
            visible: form.rhythm === EntryKind.Cyclic
            title: qsTr("Weeks with doses")
            hint: qsTr("From the first day on, every day.")
            KanteSpinBox {
                id: weeksOn
                from: 1
                to: form.mostWeeks
                value: 3
                Accessible.name: qsTr("Weeks with doses")
            }
        }
        KanteSettingRow {
            Layout.fillWidth: true
            visible: form.rhythm === EntryKind.Cyclic
            title: qsTr("Weeks without")
            hint: qsTr("Then it starts again.")
            KanteSpinBox {
                id: weeksOff
                from: 1
                to: form.mostWeeks
                value: 1
                Accessible.name: qsTr("Weeks without")
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: form.rhythm !== EntryKind.AsNeeded
            KanteSectionLabel { text: qsTr("At") }
            Repeater {
                id: timeFields
                // Their number alone: with the times the field being typed in would be made anew.
                model: form.rhythm === EntryKind.Spaced ? 1 : form.times.length
                RowLayout {
                    id: timed
                    required property int index
                    readonly property alias field: timeField
                    Layout.fillWidth: true
                    KanteTimeField {
                        id: timeField
                        Layout.fillWidth: true
                        Accessible.name: qsTr("Time")
                        onTimeEdited: (hour, minute) => form.putTime(timed.index, form.clock(hour, minute))
                        Component.onCompleted: {
                            const at = form.times[timed.index].split(":")
                            hour = at.length > 1 ? Number(at[0]) : -1
                            minute = at.length > 1 ? Number(at[1]) : -1
                        }
                    }
                    KanteToolButton {
                        // The last one goes: what stands above it stays as it is.
                        visible: form.times.length > 1 && timed.index === form.times.length - 1 && form.rhythm !== EntryKind.Spaced
                        icon.name: "edit-delete"
                        text: qsTr("Remove this time")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: form.resize(form.times.length - 1)
                    }
                }
            }
            KanteButton {
                objectName: "more"
                visible: form.rhythm !== EntryKind.Spaced && form.times.length < form.mostTimes
                text: qsTr("Another time")
                onClicked: form.resize(form.times.length + 1)
            }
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
            text: qsTr("Empty: no end. Supply, category and a dose of its own for a time are set in HealthLog.")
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
