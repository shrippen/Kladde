import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import "Metrics.js" as Metrics

// Home (Lastenheft LF-30): a bento with a tile per metric, newest value, when it was taken
// and the last seven days. Tapping a tile opens its history.
QQC2.ScrollView {
    id: view
    signal open(string kind)
    signal openLog()

    contentWidth: availableWidth
    Component.onCompleted: dashboard.reload()

    KantePullToRefresh {
        parent: view
        anchors.fill: parent
        z: 10
        flickable: view.contentItem as Flickable
        busy: dashboard.loading
        onRefreshRequested: {
            dashboard.reload()
            modules.reload()
        }
    }

    ColumnLayout {
        width: view.availableWidth
        spacing: Kirigami.Units.largeSpacing

        Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            type: Kirigami.MessageType.Error
            visible: dashboard.error.length > 0
            text: dashboard.error
        }

        // What was entered and is not in these values yet (LF-25).
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            type: entry.refused > 0 ? Kirigami.MessageType.Error
                : entry.undecided > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Information
            visible: entry.refused > 0 || entry.undecided > 0 || entry.waiting > 0
            text: entry.refused === 1 ? qsTr("An entry was not accepted.")
                : entry.refused > 1 ? qsTr("%1 entries were not accepted.").arg(entry.refused)
                : entry.undecided === 1 ? qsTr("An entry needs your decision.")
                : entry.undecided > 1 ? qsTr("%1 entries need your decision.").arg(entry.undecided)
                : entry.waiting === 1 ? qsTr("An entry waits for the server.")
                : qsTr("%1 entries wait for the server.").arg(entry.waiting)
            actions: Kirigami.Action {
                text: qsTr("Show")
                onTriggered: view.openLog()
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            type: Kirigami.MessageType.Warning
            visible: entry.warning.length > 0
            text: entry.warning
            actions: Kirigami.Action {
                visible: entry.lost
                text: qsTr("Delete the earlier entries")
                onTriggered: entry.discardLost()
            }
        }

        // The first load: say it is coming (the summary can take seconds on a large account).
        KanteLoader {
            Layout.alignment: Qt.AlignHCenter
            Layout.margins: Kirigami.Units.largeSpacing
            visible: dashboard.loading && dashboard.metrics.length === 0
        }

        KanteEmptyState {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !dashboard.loading && dashboard.error.length === 0 && dashboard.metrics.length === 0
            title: qsTr("No measurements yet")
            text: qsTr("Values arrive here from the watch and from the Log tab.")
        }

        KanteBento {
            id: bento
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing

            // These need the width; the others stand in pairs.
            readonly property var wideKinds: ["sleep", "bloodPressure"]
            readonly property var smallKinds: dashboard.metrics.map(m => m.kind).filter(k => !wideKinds.includes(k))

            // On a phone the last small tile fills the row it would be alone in.
            function span(kind) {
                const alone = columns === 2 && smallKinds.length % 2 === 1 && kind === smallKinds[smallKinds.length - 1]
                return alone || wideKinds.includes(kind) ? 2 : 1
            }

            Repeater {
                model: dashboard.metrics

                KanteBentoTile {
                    id: tile
                    required property var modelData
                    readonly property bool drawn: modelData.sparkline.length > 1
                    key: modelData.kind
                    columnSpan: bento.span(modelData.kind)
                    icon.name: Metrics.icon(modelData.kind)
                    text: Metrics.title(modelData.kind)
                    figure: modelData.value
                    // Steps count themselves: their unit is the name.
                    unit: [modelData.kind === "steps" ? "" : modelData.unit, modelData.when].filter(p => p.length > 0).join(", ")
                    // What the line shows: HealthLog sends the last days that have a value.
                    hint: [drawn ? qsTr("%1 days").arg(modelData.sparkline.length) : "", modelData.trend]
                          .filter(p => p.length > 0).join(" · ")
                    onClicked: view.open(modelData.kind)

                    KanteSparkline {
                        Layout.fillWidth: true
                        Layout.preferredHeight: KanteStyle.unit(32)
                        visible: tile.drawn
                        values: tile.modelData.sparkline
                        minValue: tile.modelData.scaleMin
                    }
                }
            }
        }
    }
}
