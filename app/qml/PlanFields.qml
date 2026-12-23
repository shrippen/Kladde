import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// How often and when a medication is taken (Lastenheft LF-54), for a new one and to change one.
ColumnLayout {
    id: fields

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
    // As of the last look at the fields.
    property bool readable: true
    onRhythmChanged: readable = true
    // What load() was given.
    property var loaded: undefined
    // The user changed something.
    property bool touched: false
    readonly property var entered: ({
        rhythm: rhythm, days: days, times: times,
        everyWeeks: everyWeeks.value, spacing: gap.value, weeksOn: weeksOn.value, weeksOff: weeksOff.value
    })
    readonly property string fault: readable ? "" : qsTr("One of the times is not a time.")

    spacing: Kirigami.Units.largeSpacing

    // Shows this one, as medications.list has it.
    function load(plan) {
        loaded = plan
        days = plan.days
        times = plan.times.length > 0 ? plan.times : ["08:00"]
        // The rest stays at what is offered.
        if (plan.rhythm === EntryKind.Weekly) {
            everyWeeks.value = plan.everyWeeks
        } else if (plan.rhythm === EntryKind.Spaced) {
            gap.value = plan.spacing
        } else if (plan.rhythm === EntryKind.Cyclic) {
            weeksOn.value = plan.weeksOn
            weeksOff.value = plan.weeksOff
        }
        rhythm = plan.rhythm
        for (let i = 0; i < timeFields.count; ++i) {
            timeFields.itemAt(i).show()
        }
    }
    function clock(hour, minute) {
        return hour < 0 ? "" : String(hour).padStart(2, "0") + ":" + String(minute).padStart(2, "0")
    }
    function putTime(index, text) {
        readable = true
        touched = true
        times = times.map((t, i) => i === index ? text : t)
    }
    function toggleDay(day) {
        touched = true
        days = days.indexOf(day) < 0 ? days.concat([day]) : days.filter(d => d !== day)
    }
    // What is still being typed counts too: the fields tell it only when they are left.
    function commit() {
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
        commit()
        if (readable) {
            touched = true
            times = to > times.length ? times.concat([""]) : times.slice(0, to)
        }
    }

    KanteSectionLabel { text: qsTr("How often") }
    KanteComboBox {
        objectName: "rhythm"
        Layout.fillWidth: true
        model: fields.rhythms.map(r => r.text)
        currentIndex: fields.rhythms.findIndex(r => r.value === fields.rhythm)
        Accessible.name: qsTr("How often")
        onActivated: index => {
            fields.touched = true
            fields.rhythm = fields.rhythms[index].value
        }
    }
    Flow {
        Layout.fillWidth: true
        visible: fields.rhythm === EntryKind.Weekly
        spacing: Kirigami.Units.smallSpacing
        Repeater {
            model: 7
            KanteChip {
                required property int index
                readonly property int day: index + 1
                text: Qt.locale().standaloneDayName(day % 7, Locale.ShortFormat)
                choice: true
                checkable: true
                checked: fields.days.indexOf(day) >= 0
                onClicked: fields.toggleDay(day)
            }
        }
    }
    KanteSettingRow {
        Layout.fillWidth: true
        visible: fields.rhythm === EntryKind.Weekly
        title: qsTr("Every how many weeks")
        hint: qsTr("Counted from the week of the first day.")
        KanteSpinBox {
            id: everyWeeks
            from: 1
            to: fields.mostWeeks
            value: 1
            Accessible.name: qsTr("Every how many weeks")
            onValueModified: fields.touched = true
        }
    }
    KanteSettingRow {
        Layout.fillWidth: true
        visible: fields.rhythm === EntryKind.Spaced
        title: qsTr("Days after the last dose")
        hint: qsTr("Taken late, the next one moves too. HealthLog's daily plan leaves such doses out: Kladde only names them, they are recorded in HealthLog.")
        KanteSpinBox {
            id: gap
            from: 1
            to: fields.mostDays
            value: 2
            editable: true
            Accessible.name: qsTr("Days after the last dose")
            onValueModified: fields.touched = true
        }
    }
    KanteSettingRow {
        Layout.fillWidth: true
        visible: fields.rhythm === EntryKind.Cyclic
        title: qsTr("Weeks with doses")
        hint: qsTr("From the first day on, every day.")
        KanteSpinBox {
            id: weeksOn
            from: 1
            to: fields.mostWeeks
            value: 3
            Accessible.name: qsTr("Weeks with doses")
            onValueModified: fields.touched = true
        }
    }
    KanteSettingRow {
        Layout.fillWidth: true
        visible: fields.rhythm === EntryKind.Cyclic
        title: qsTr("Weeks without")
        hint: qsTr("Then it starts again.")
        KanteSpinBox {
            id: weeksOff
            from: 1
            to: fields.mostWeeks
            value: 1
            Accessible.name: qsTr("Weeks without")
            onValueModified: fields.touched = true
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: fields.rhythm !== EntryKind.AsNeeded
        KanteSectionLabel { text: qsTr("At") }
        Repeater {
            id: timeFields
            // Their number alone: with the times the field being typed in would be made anew.
            model: fields.rhythm === EntryKind.Spaced ? 1 : fields.times.length
            RowLayout {
                id: timed
                required property int index
                readonly property alias field: timeField
                Layout.fillWidth: true

                function show() {
                    const at = fields.times[index].split(":")
                    timeField.hour = at.length > 1 ? Number(at[0]) : -1
                    timeField.minute = at.length > 1 ? Number(at[1]) : -1
                }
                Component.onCompleted: show()

                KanteTimeField {
                    id: timeField
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Time")
                    onTimeEdited: (hour, minute) => fields.putTime(timed.index, fields.clock(hour, minute))
                }
                KanteToolButton {
                    // The last one goes: what stands above it stays as it is.
                    visible: fields.times.length > 1 && timed.index === fields.times.length - 1 && fields.rhythm !== EntryKind.Spaced
                    icon.name: "edit-delete"
                    text: qsTr("Remove this time")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: fields.resize(fields.times.length - 1)
                }
            }
        }
        KanteButton {
            objectName: "more"
            visible: fields.rhythm !== EntryKind.Spaced && fields.times.length < fields.mostTimes
            text: qsTr("Another time")
            onClicked: fields.resize(fields.times.length + 1)
        }
    }
}
