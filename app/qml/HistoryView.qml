import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import "Metrics.js" as Metrics

// History (Lastenheft LF-31): one metric over a week, a month, half a year or a year,
// as a bento of a line chart with its scale, average, change and range.
QQC2.ScrollView {
    id: view
    signal openEntries(int kind)

    contentWidth: availableWidth

    readonly property var ranges: [7, 30, 182, 365]
    Component.onCompleted: history.reload()

    ColumnLayout {
        width: view.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

        KanteComboBox {
            Layout.fillWidth: true
            model: history.kinds.map(k => Metrics.title(k))
            currentIndex: history.kinds.indexOf(history.kind)
            onActivated: index => history.kind = history.kinds[index]
            Accessible.name: qsTr("Metric")
        }
        KanteSegmented {
            Layout.fillWidth: true
            model: [qsTr("Week"), qsTr("Month"), qsTr("6 months"), qsTr("Year")]
            currentIndex: view.ranges.indexOf(history.days)
            onActivated: index => history.days = view.ranges[index]
        }

        KanteLoader {
            Layout.alignment: Qt.AlignHCenter
            visible: history.loading && history.count === 0
        }
        KanteEmptyState {
            Layout.fillWidth: true
            visible: !history.loading && history.count === 0 && history.error.length === 0
            title: qsTr("Nothing in this range")
            text: qsTr("Choose a longer range or another metric.")
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: history.count > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
            visible: history.error.length > 0
            text: history.error
        }

        KanteBento {
            Layout.fillWidth: true
            visible: history.count > 0

            KanteCard {
                property string key: "chart"
                property int columnSpan: 2
                property int rowSpan: 2
                borderColor: KanteStyle.frameColor
                chamfer: KanteStyle.chamferSmall
                implicitHeight: Kirigami.Units.gridUnit * 17

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.smallSpacing

                    KanteLineChart {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        series: history.series
                        labels: history.labels
                        thresholds: history.limits
                        minValue: history.minValue
                        unit: Metrics.unit(history.unit)
                        axis: true
                    }
                    // The time axis: first and last day of the range shown.
                    RowLayout {
                        Layout.fillWidth: true
                        QQC2.Label {
                            text: history.labels.length > 0 ? history.labels[0] : ""
                            font: KanteStyle.smallFont
                            color: KanteStyle.mutedTextColor
                        }
                        // Between them while HealthLog is still asked: of when these are.
                        QQC2.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: history.asOf
                            font: KanteStyle.smallFont
                            color: KanteStyle.mutedTextColor
                        }
                        QQC2.Label {
                            text: history.labels.length > 0 ? history.labels[history.labels.length - 1] : ""
                            font: KanteStyle.smallFont
                            color: KanteStyle.mutedTextColor
                        }
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: history.waiting > 0
                        text: history.waiting === 1 ? qsTr("With an entry HealthLog does not count in the figures below yet.")
                            : qsTr("With %1 entries HealthLog does not count in the figures below yet.").arg(history.waiting)
                        font: KanteStyle.smallFont
                        color: KanteStyle.mutedTextColor
                        wrapMode: Text.Wrap
                    }
                    // Blood pressure has two lines: say which is which.
                    RowLayout {
                        visible: history.kind === "bloodPressure"
                        spacing: Kirigami.Units.largeSpacing
                        Repeater {
                            model: [qsTr("Systolic"), qsTr("Diastolic")]
                            RowLayout {
                                required property string modelData
                                required property int index
                                KanteSwatch {
                                    size: KanteSwatch.Size.Dense
                                    swatchColor: KanteStyle.dataColor(parent.index)
                                }
                                QQC2.Label {
                                    text: parent.modelData
                                    font: KanteStyle.smallFont
                                }
                            }
                        }
                    }
                }
            }
            // The unit stands on the axis.
            StatTile {
                key: "mean"
                label: qsTr("Average")
                value: history.mean
            }
            StatTile {
                key: "change"
                // HealthLog's change is that of the first value (systolic for blood pressure).
                label: history.kind === "bloodPressure" ? qsTr("Change, systolic") : qsTr("Change")
                value: history.change
                trend: history.changeTrend
                good: history.changeGood
            }
            StatTile {
                key: "low"
                label: qsTr("Lowest")
                value: history.low
            }
            StatTile {
                key: "high"
                label: qsTr("Highest")
                value: history.high
            }
        }
        KanteButton {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: entries.lists(history.kind)
            text: qsTr("Single entries")
            onClicked: view.openEntries(entries.kindOf(history.kind))
        }
    }
}
