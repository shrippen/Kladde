import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// The fields of one entry: its values, when and a note, checked against plausible ranges.
// Empty for a new one (fresh), filled for one HealthLog has (load).
ColumnLayout {
    id: form
    property int kind: EntryKind.Weight
    // A connected service's number, and a time that stays.
    property bool valuesLocked: false
    property bool timeLocked: false
    readonly property KindWords words: KindWords {}
    readonly property var about: words.of(kind)

    property var values: ({})
    readonly property int usualMood: 3
    property int mood: usualMood
    readonly property int usualContext: EntryKind.Random
    // HealthLog has glucose without one: it stays so until one is chosen.
    readonly property int noContext: -1
    property int context: usualContext
    property alias note: noteField.text
    // A blood pressure HealthLog has without a pulse gets none here: it is a row of its own.
    property bool withPulse: true
    // Something was typed or chosen.
    property bool touched: false
    property bool timeTouched: false

    readonly property var entered: kind === EntryKind.Mood ? { value: mood }
        : kind === EntryKind.Glucose && context !== noContext ? Object.assign({}, values, { context: context }) : values
    // HealthLog's entry that is changed; empty: a new one.
    property string entryId: ""
    readonly property var invalid: (entryId.length > 0 ? entries.invalidFields(entryId, entered) : entry.invalidFields(kind, entered))
        .filter(field => field !== "context" || context !== noContext)
    readonly property bool complete: (valuesLocked || invalid.length === 0) && dateField.date !== null

    spacing: Kirigami.Units.largeSpacing

    function fresh() {
        withPulse = true
        show({}, new Date(), "")
        context = usualContext
    }
    // `fields` as Entries.rows gives them.
    function load(fields, at, text) {
        withPulse = fields.pulse !== undefined
        show(fields, at, text)
    }
    function show(fields, at, text) {
        // The day alone: the field takes a time of day in it for a change on leaving.
        dateField.date = new Date(at.getFullYear(), at.getMonth(), at.getDate())
        timeField.hour = at.getHours()
        timeField.minute = at.getMinutes()
        values = fields
        noteField.text = text
        mood = kind === EntryKind.Mood && fields.value ? Number(fields.value) : usualMood
        context = fields.context !== undefined ? Number(fields.context) : noContext
        touched = false
        timeTouched = false
    }
    // Units come with HealthLog's answer: a number typed for another one would be taken for this.
    readonly property string unit: entry.units[kind] ?? ""
    onUnitChanged: {
        const v = Object.assign({}, form.values)
        delete v.value
        form.values = v
    }
    function touchTime() {
        touched = true
        timeTouched = true
    }
    function when() {
        const d = dateField.date || new Date()
        return new Date(d.getFullYear(), d.getMonth(), d.getDate(),
                        Math.max(0, timeField.hour), Math.max(0, timeField.minute))
    }

    ColumnLayout {
        Layout.fillWidth: true
        enabled: !form.valuesLocked
        spacing: Kirigami.Units.largeSpacing

        Repeater {
            model: form.about.fields.filter(f => f.name !== "pulse" || form.withPulse)

            ColumnLayout {
                id: field
                required property var modelData
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                readonly property string text: form.values[modelData.name] !== undefined ? form.values[modelData.name] : ""
                readonly property bool bad: text.length > 0 && form.invalid.indexOf(modelData.name) >= 0

                KanteSectionLabel { text: field.modelData.label }
                RowLayout {
                    Layout.fillWidth: true
                    KanteTextField {
                        Layout.fillWidth: true
                        text: field.text
                        invalid: field.bad
                        inputMethodHints: Qt.ImhFormattedNumbersOnly
                        placeholderText: entry.range(form.kind, field.modelData.name)
                        Accessible.name: field.modelData.label
                        onTextEdited: {
                            const v = Object.assign({}, form.values)
                            if (text.length > 0)
                                v[field.modelData.name] = text
                            else
                                delete v[field.modelData.name]
                            form.values = v
                            form.touched = true
                        }
                    }
                    QQC2.Label {
                        text: field.modelData.unit
                        color: KanteStyle.mutedTextColor
                    }
                }
                QQC2.Label {
                    visible: field.bad
                    color: KanteStyle.negativeTextColor
                    font: KanteStyle.smallFont
                    text: field.modelData.name === "diastolic"
                          ? qsTr("Between %1 mmHg and below the systolic value").arg(entry.range(form.kind, "diastolic"))
                          : qsTr("Expected %1").arg(entry.range(form.kind, field.modelData.name))
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: form.kind === EntryKind.Mood
            KanteSectionLabel { text: qsTr("How are you?") }
            KanteSegmented {
                Layout.fillWidth: true
                model: form.words.moods
                currentIndex: form.mood - 1
                onActivated: index => {
                    form.mood = index + 1
                    form.touched = true
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: form.kind === EntryKind.Glucose
            KanteSectionLabel { text: qsTr("Measured") }
            KanteComboBox {
                Layout.fillWidth: true
                model: form.words.contexts.map(c => c.text)
                currentIndex: form.words.contexts.findIndex(c => c.value === form.context)
                displayText: currentIndex < 0 ? qsTr("Not given") : currentText
                Accessible.name: qsTr("Measured")
                onActivated: index => {
                    form.context = form.words.contexts[index].value
                    form.touched = true
                }
            }
        }
    }

    KanteSectionLabel { text: qsTr("When") }
    RowLayout {
        Layout.fillWidth: true
        enabled: !form.timeLocked
        KanteDateField {
            id: dateField
            Layout.fillWidth: true
            Accessible.name: qsTr("Date")
            onDateEdited: form.touchTime()
        }
        KanteTimeField {
            id: timeField
            // Material pads more than Kante counts on.
            Layout.preferredWidth: implicitWidth + Kirigami.Units.gridUnit
            Accessible.name: qsTr("Time")
            onTimeEdited: form.touchTime()
        }
    }

    KanteSectionLabel { text: qsTr("Note") }
    KanteTextField {
        id: noteField
        Layout.fillWidth: true
        placeholderText: qsTr("Optional")
        Accessible.name: qsTr("Note")
        onTextEdited: form.touched = true
    }
}
