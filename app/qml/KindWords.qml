import QtQuick
import Kladde.Core
import "Metrics.js" as Metrics

// What the pages call a kind of entry and its values.
QtObject {
    readonly property var moods: [qsTr("Awful"), qsTr("Bad"), qsTr("Okay"), qsTr("Good"), qsTr("Great")]
    readonly property var contexts: [
        { value: EntryKind.Fasting, text: qsTr("Fasting") },
        { value: EntryKind.AfterMeal, text: qsTr("After a meal") },
        { value: EntryKind.Random, text: qsTr("At any time") },
        { value: EntryKind.Bedtime, text: qsTr("Before sleeping") }
    ]

    // A kind and what its form asks for: { kind, metric, label, fields: [{ name, label, unit }] }
    function of(kind) {
        const metric = entry.metric(kind)
        const label = Metrics.title(metric)
        const unit = Metrics.unit(entry.units[kind])
        const value = { name: "value", label: label, unit: unit }
        const fields = kind === EntryKind.Mood ? []
            : kind === EntryKind.BloodPressure
            ? [{ name: "systolic", label: qsTr("Systolic"), unit: unit },
               { name: "diastolic", label: qsTr("Diastolic"), unit: unit },
               { name: "pulse", label: qsTr("Pulse (optional)"), unit: Metrics.unit("bpm") }]
            : [value]
        return { kind: kind, metric: metric, label: label, fields: fields }
    }

    // "72.5 kg", a mood by its name; `text` as entryText gives it.
    function value(kind, text) {
        return kind === EntryKind.Mood ? moods[Number(text) - 1] : (text + " " + of(kind).fields[0].unit).trim()
    }
}
