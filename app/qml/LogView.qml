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
    signal openEntries(int kind)

    contentWidth: availableWidth

    // Without the kinds whose module is off in HealthLog; the last used first.
    readonly property var kinds: entry.kinds.map(k => words.of(k))
    // As many tiles as a phone shows at once; the others behind a button.
    readonly property int firstTiles: 6
    property bool all: false
    readonly property KindWords words: KindWords {}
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
    property alias values: editor.values
    property alias mood: editor.mood
    // Something was typed or chosen in the form.
    property alias touched: editor.touched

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
        all = false
        return was
    }
    // The latest value of a kind, as Home shows it.
    function latest(metric) {
        return dashboard.metrics.find(m => m.kind === metric)
    }
    function fresh() {
        editor.fresh()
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
            view.back()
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
            words: view.words
        }

        KanteBento {
            Layout.fillWidth: true
            visible: !view.picked

            Repeater {
                model: view.all ? view.kinds : view.kinds.slice(0, view.firstTiles)

                KanteBentoTile {
                    required property var modelData
                    readonly property var latest: view.latest(modelData.metric)
                    key: modelData.metric
                    icon.name: Metrics.icon(modelData.metric)
                    text: modelData.label
                    figure: latest?.value ?? ""
                    unit: latest ? Metrics.under(latest)
                        : dashboard.loading || !dashboard.covers(modelData.metric) ? ""
                        : dashboard.error.length > 0 ? qsTr("not loaded") : qsTr("no value yet")
                    onClicked: view.open(modelData.kind)
                }
            }
        }
        KanteButton {
            Layout.alignment: Qt.AlignHCenter
            visible: !view.picked && !view.all && view.kinds.length > view.firstTiles
            text: qsTr("More kinds")
            onClicked: view.all = true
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

            EntryForm {
                id: editor
                Layout.fillWidth: true
                kind: view.current.kind
            }

            KanteButton {
                Layout.fillWidth: true
                text: qsTr("Save")
                emphasis: KanteButton.Emphasis.Primary
                enabled: editor.complete
                onClicked: entry.save(view.current.kind, editor.entered, editor.when(), editor.note)
            }
            KanteButton {
                Layout.fillWidth: true
                visible: entries.lists(view.current.metric)
                text: qsTr("Earlier entries")
                onClicked: view.openEntries(view.current.kind)
            }
        }
    }
}
