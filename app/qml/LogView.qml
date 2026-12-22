import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core
import "Metrics.js" as Metrics

// Log (Lastenheft LF-33): one value by hand, checked against plausible ranges
// before it is sent. First a tile per kind with its latest value, then the form of the one
// tapped. Blood pressure goes as systolic and diastolic, the pulse with it.
// Above it what HealthLog does not have yet.
QQC2.ScrollView {
    id: view
    signal saved()

    contentWidth: availableWidth

    readonly property var forms: [
        { kind: EntryKind.Weight, metric: "weight", label: qsTr("Weight"),
          fields: [{ name: "value", label: qsTr("Weight"), unit: "kg" }] },
        { kind: EntryKind.BloodPressure, metric: "bloodPressure", label: qsTr("Blood pressure"),
          fields: [{ name: "systolic", label: qsTr("Systolic"), unit: "mmHg" },
                   { name: "diastolic", label: qsTr("Diastolic"), unit: "mmHg" },
                   { name: "pulse", label: qsTr("Pulse (optional)"), unit: Metrics.unit("bpm") }] },
        { kind: EntryKind.Pulse, metric: "pulse", label: qsTr("Pulse"),
          fields: [{ name: "value", label: qsTr("Pulse"), unit: Metrics.unit("bpm") }] },
        { kind: EntryKind.BodyFat, metric: "bodyFat", label: qsTr("Body fat"),
          fields: [{ name: "value", label: qsTr("Body fat"), unit: "%" }] },
        { kind: EntryKind.Mood, metric: "mood", label: qsTr("Mood"), fields: [] }
    ]
    // Without the kinds whose module is off in HealthLog.
    readonly property var kinds: forms.filter(f => entry.kinds.indexOf(f.kind) >= 0)
    // A tile was tapped: its form is open.
    property bool picked: false
    // The chosen kind, not its place in the list: what is typed belongs to it.
    property int kind: EntryKind.Weight
    readonly property var current: kinds.find(k => k.kind === kind) || kinds[0]
    onKindsChanged: {
        if (!kinds.some(k => k.kind === kind)) {
            kind = kinds[0].kind
            fresh()
            picked = false
        }
    }
    property var values: ({})
    readonly property var moods: [qsTr("Awful"), qsTr("Bad"), qsTr("Okay"), qsTr("Good"), qsTr("Great")]
    readonly property int usualMood: 3
    property int mood: usualMood
    // Something was typed or chosen in the form.
    property bool touched: false
    readonly property var entered: current.kind === EntryKind.Mood ? { value: mood } : values
    readonly property var invalid: entry.invalidFields(current.kind, entered)

    // Another kind starts empty; the same one goes on, unless nothing is chosen: then it is now.
    function open(newKind) {
        if (kind !== newKind || !touched) {
            kind = newKind
            fresh()
        }
        picked = true
    }
    // Back to the tiles; false: they are what is shown.
    function back() {
        const was = picked
        picked = false
        return was
    }
    // The latest value of a kind, as Home shows it.
    function latest(metric) {
        return dashboard.metrics.find(m => m.kind === metric)
    }
    function fresh() {
        const now = new Date()
        // The day alone: the field takes a time of day in it for a change on leaving.
        dateField.date = new Date(now.getFullYear(), now.getMonth(), now.getDate())
        timeField.hour = now.getHours()
        timeField.minute = now.getMinutes()
        values = {}
        noteField.text = ""
        mood = usualMood
        touched = false
    }
    function when() {
        const d = dateField.date || new Date()
        return new Date(d.getFullYear(), d.getMonth(), d.getDate(),
                        Math.max(0, timeField.hour), Math.max(0, timeField.minute))
    }

    Component.onCompleted: fresh()
    // An empty form left open overnight is as of now.
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive && !view.touched) {
                view.fresh()
            }
        }
    }
    Connections {
        target: entry
        function onSaved() {
            view.fresh()
            view.picked = false
            view.saved()
        }
    }

    ColumnLayout {
        width: view.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

        OpenEntries {
            Layout.fillWidth: true
            forms: view.forms
            moods: view.moods
        }

        KanteBento {
            Layout.fillWidth: true
            visible: !view.picked

            Repeater {
                model: view.kinds

                KanteBentoTile {
                    required property var modelData
                    readonly property var latest: view.latest(modelData.metric)
                    key: modelData.metric
                    icon.name: Metrics.icon(modelData.metric)
                    text: modelData.label
                    figure: latest?.value ?? ""
                    unit: latest ? Metrics.under(latest)
                        : dashboard.loading ? ""
                        : dashboard.error.length > 0 ? qsTr("not loaded") : qsTr("no value yet")
                    onClicked: view.open(modelData.kind)
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: view.picked
            spacing: Kirigami.Units.largeSpacing

            RowLayout {
                Layout.fillWidth: true
                KanteToolButton {
                    icon.name: "go-previous"
                    text: qsTr("Back")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: view.back()
                }
                KanteHeading {
                    Layout.fillWidth: true
                    level: 4
                    text: view.current.label
                }
            }

            Repeater {
                model: view.current.fields

                ColumnLayout {
                    id: field
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    readonly property string text: view.values[modelData.name] !== undefined ? view.values[modelData.name] : ""
                    readonly property bool bad: text.length > 0 && view.invalid.indexOf(modelData.name) >= 0

                    KanteSectionLabel { text: field.modelData.label }
                    RowLayout {
                        Layout.fillWidth: true
                        KanteTextField {
                            Layout.fillWidth: true
                            text: field.text
                            invalid: field.bad
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            placeholderText: entry.range(view.current.kind, field.modelData.name)
                            Accessible.name: field.modelData.label
                            onTextEdited: {
                                const v = Object.assign({}, view.values)
                                if (text.length > 0)
                                    v[field.modelData.name] = text
                                else
                                    delete v[field.modelData.name]
                                view.values = v
                                view.touched = true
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
                              ? qsTr("Between %1 mmHg and below the systolic value").arg(entry.range(view.current.kind, "diastolic"))
                              : qsTr("Expected %1").arg(entry.range(view.current.kind, field.modelData.name))
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: view.current.kind === EntryKind.Mood
                KanteSectionLabel { text: qsTr("How are you?") }
                KanteSegmented {
                    Layout.fillWidth: true
                    model: view.moods
                    currentIndex: view.mood - 1
                    onActivated: index => {
                        view.mood = index + 1
                        view.touched = true
                    }
                }
            }

            KanteSectionLabel { text: qsTr("When") }
            RowLayout {
                Layout.fillWidth: true
                KanteDateField {
                    id: dateField
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Date")
                    onDateEdited: view.touched = true
                }
                KanteTimeField {
                    id: timeField
                    // Material pads more than Kante counts on.
                    Layout.preferredWidth: implicitWidth + Kirigami.Units.gridUnit
                    Accessible.name: qsTr("Time")
                    onTimeEdited: view.touched = true
                }
            }

            KanteSectionLabel { text: qsTr("Note") }
            KanteTextField {
                id: noteField
                Layout.fillWidth: true
                placeholderText: qsTr("Optional")
                Accessible.name: qsTr("Note")
                onTextEdited: view.touched = true
            }

            KanteButton {
                Layout.fillWidth: true
                text: qsTr("Save")
                emphasis: KanteButton.Emphasis.Primary
                enabled: view.invalid.length === 0 && dateField.date !== null
                onClicked: entry.save(view.current.kind, view.entered, view.when(), noteField.text)
            }
        }
    }
}
