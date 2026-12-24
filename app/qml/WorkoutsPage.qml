import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import "Metrics.js" as Metrics

// The trainings HealthLog has (Lastenheft LF-43): tapping one shows its figures, its pulse and
// how long it was in which zone.
Kirigami.Page {
    id: page
    title: open ? Metrics.sport(workouts.chosen.sport) : Metrics.title("workouts")
    padding: 0

    readonly property bool open: workouts.chosen.id.length > 0

    // Android's Back key: the training first; false: the list is what is shown.
    function back() {
        const was = open
        workouts.close()
        return was
    }
    // Opened again it starts with the list.
    Component.onDestruction: workouts.close()

    ListView {
        id: list
        anchors.fill: parent
        visible: !page.open
        clip: true
        model: workouts.rows
        // More of them must not throw the reader back to the top.
        property real kept: 0
        onMovementEnded: kept = contentY
        onModelChanged: Qt.callLater(() => contentY = Math.min(kept, Math.max(0, contentHeight - height)))

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.smallSpacing
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: workouts.rows.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: workouts.error.length > 0
                text: workouts.error
            }
            KanteEmptyState {
                Layout.fillWidth: true
                visible: !workouts.loading && workouts.rows.length === 0 && workouts.error.length === 0
                title: qsTr("No trainings yet")
                text: qsTr("HealthLog shows here what your watch and apps have recorded.")
            }
        }
        delegate: KanteListRow {
            required property var modelData
            width: list.width
            text: Metrics.sport(modelData.sport)
            subtitle: modelData.when + "\n" + modelData.about
            overflow: KanteListRow.Overflow.Wrap
            focusOnClick: false
            onClicked: workouts.choose(modelData.id)
        }
        footer: ColumnLayout {
            width: list.width
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: workouts.loading
            }
            KanteButton {
                objectName: "older"
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: workouts.more && !workouts.loading
                text: qsTr("Older trainings")
                onClicked: workouts.loadMore()
            }
        }
    }

    QQC2.ScrollView {
        id: detail
        anchors.fill: parent
        visible: page.open
        contentWidth: availableWidth

        ColumnLayout {
            width: detail.availableWidth - 2 * Kirigami.Units.largeSpacing
            x: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                KanteToolButton {
                    objectName: "backToList"
                    icon.name: "go-previous"
                    text: qsTr("Back")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.back()
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: workouts.chosen.when
                    wrapMode: Text.Wrap
                    color: KanteStyle.mutedTextColor
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Warning
                visible: workouts.chosenError.length > 0
                text: workouts.chosenError
            }
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                visible: workouts.chosenLoading
            }
            KanteCard {
                objectName: "pulse"
                Layout.fillWidth: true
                visible: workouts.pulse.length > 1
                borderColor: KanteStyle.frameColor
                chamfer: KanteStyle.chamferSmall
                implicitHeight: Kirigami.Units.gridUnit * 15

                KanteLineChart {
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing
                    series: [workouts.pulse]
                    labels: workouts.times
                    minValue: workouts.pulseFloor
                    unit: Metrics.unit("bpm")
                    axis: true
                    // No value where none was measured.
                    readout: !workouts.pulseGaps
                    yTitle: Metrics.title("pulse")
                    xTitle: qsTr("Time since the start")
                    xStart: workouts.times[0] ?? ""
                    xEnd: workouts.times[workouts.times.length - 1] ?? ""
                }
            }
            QQC2.Label {
                objectName: "gaps"
                Layout.fillWidth: true
                visible: workouts.pulseGaps && workouts.pulse.length > 1
                wrapMode: Text.Wrap
                color: KanteStyle.mutedTextColor
                text: qsTr("The pulse was not measured throughout; the line goes straight on over the gaps.")
            }
            Repeater {
                model: workouts.figures
                KanteListRow {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    focusOnClick: false
                    trailing: QQC2.Label { text: modelData.value }
                }
            }
            KanteSectionLabel {
                Layout.topMargin: Kirigami.Units.largeSpacing
                visible: workouts.zones.length > 0
                text: qsTr("Pulse zones")
            }
            Repeater {
                model: workouts.zones
                KanteListRow {
                    required property var modelData
                    Layout.fillWidth: true
                    text: qsTr("Zone %1").arg(modelData.zone)
                    subtitle: modelData.range
                    focusOnClick: false
                    trailing: QQC2.Label { text: modelData.time }
                }
            }
            Item { Layout.preferredHeight: Kirigami.Units.largeSpacing }
        }
    }
}
