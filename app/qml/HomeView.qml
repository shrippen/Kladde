import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import "Metrics.js" as Metrics

// Home (Lastenheft LF-30, LF-41): a bento with a tile per metric, newest value, when it was
// taken and the last seven days. Tapping a tile opens its history. While arranging a tap picks a
// tile and moves it; the panel below says its size and hides it.
ColumnLayout {
    id: view
    signal open(string kind)
    signal openLog()
    signal enter(int kind)

    readonly property alias arranging: grid.picking
    spacing: 0

    Component.onCompleted: dashboard.reload()
    onArrangingChanged: if (arranging) due.close()
    onVisibleChanged: {
        if (!visible) {
            due.close()
            settle()
        }
    }

    // Closes what is open below a dose or reminder, or ends arranging; false: neither was on.
    function back() {
        return due.close() || settle()
    }
    // Ends arranging and saves; false: that was not on.
    function settle() {
        const was = grid.picking
        grid.picking = false
        if (was) {
            arrangement.save()
        }
        return was
    }

    QQC2.ScrollView {
        id: page
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth

        KantePullToRefresh {
            parent: page
            anchors.fill: parent
            z: 10
            flickable: page.contentItem as Flickable
            busy: dashboard.loading
            onRefreshRequested: {
                dashboard.reload()
                medications.reload()
                reminders.reload()
                modules.reload()
                arrangement.reload()
            }
        }

        ColumnLayout {
            width: page.availableWidth
            spacing: Kirigami.Units.largeSpacing

            Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                // With values of an earlier time: it says of which.
                type: dashboard.metrics.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: dashboard.error.length > 0
                text: dashboard.error
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                visible: arrangement.error.length > 0
                text: arrangement.error
                actions: Kirigami.Action {
                    text: qsTr("Try again")
                    onTriggered: arrangement.save()
                }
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

            DueList {
                id: due
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                enabled: !view.arranging
                onEnter: kind => view.enter(kind)
            }

            // The first load: say it is coming (the summary can take seconds on a large account).
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: dashboard.metrics.length === 0 ? dashboard.loading : !arrangement.settled
            }

            KanteEmptyState {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: !dashboard.loading && dashboard.error.length === 0 && dashboard.metrics.length === 0
                title: qsTr("No measurements yet")
                text: qsTr("Values arrive here from the watch and from the Log tab.")
            }

            // Values, but every tile hidden: by hand, or as HealthLog shows none older than 90 days.
            KanteEmptyState {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: grid.visible && !view.arranging && dashboard.metrics.length > 0
                         && dashboard.metrics.every(m => arrangement.hidden.includes(m.kind))
                title: qsTr("No tile is shown")
                text: qsTr("Arrange brings hidden tiles back.")
            }

            KanteBento {
                id: grid
                visible: arrangement.settled
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing

                // These need the width; the others stand in pairs.
                readonly property var wideKinds: ["sleep", "bloodPressure"]
                readonly property var smallKinds: dashboard.metrics.map(m => m.kind)
                    .filter(k => !arrangement.hidden.includes(k) && spanOf(k) === 1)
                    .sort((a, b) => arrangement.order.indexOf(a) - arrangement.order.indexOf(b))
                // Only then: what is moved is saved as arranging ends.
                arrangeable: picking
                order: arrangement.order
                onArranged: order => arrangement.setOrder(order)

                // As chosen, else as it needs.
                function spanOf(kind) {
                    const size = arrangement.sizes[kind] ?? (wideKinds.includes(kind) ? KanteBento.Size.Wide : KanteBento.Size.Small)
                    return size === KanteBento.Size.Small ? 1 : 2
                }

                // On a phone the last small tile fills the row it would be alone in.
                function span(kind) {
                    const alone = columns === 2 && smallKinds.length % 2 === 1 && kind === smallKinds[smallKinds.length - 1]
                        && arrangement.sizes[kind] === undefined
                    return alone ? 2 : spanOf(kind)
                }

                Repeater {
                    model: dashboard.metrics

                    KanteBentoTile {
                        id: tile
                        required property var modelData
                        readonly property bool drawn: modelData.sparkline.length > 1
                        key: modelData.kind
                        columnSpan: grid.span(modelData.kind)
                        rowSpan: arrangement.sizes[modelData.kind] === KanteBento.Size.Big ? 2 : 1
                        shown: !arrangement.hidden.includes(modelData.kind)
                        icon.name: Metrics.icon(modelData.kind)
                        text: Metrics.title(modelData.kind)
                        figure: modelData.value
                        unit: Metrics.under(modelData)
                        // What the line shows: HealthLog sends the last days that have a value.
                        hint: [drawn ? qsTr("%1 days").arg(modelData.sparkline.length) : "", modelData.trend]
                              .filter(p => p.length > 0).join(" · ")
                        onClicked: view.open(modelData.kind)

                        KanteSparkline {
                            Layout.fillWidth: true
                            Layout.preferredHeight: KanteStyle.unit(32)
                            Layout.fillHeight: tile.rowSpan > 1
                            visible: tile.drawn
                            values: tile.modelData.sparkline
                            minValue: tile.modelData.scaleMin
                        }
                    }
                }
            }

            KanteButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                visible: !view.arranging && grid.visible && dashboard.metrics.length > 0
                enabled: !arrangement.busy
                text: qsTr("Arrange")
                onClicked: grid.picking = true
            }
        }
    }

    KanteBentoPanel {
        Layout.fillWidth: true
        visible: view.arranging
        bento: grid
        sizeTexts: [qsTr("Small"), qsTr("Wide"), qsTr("Big")]
        tipText: qsTr("Tap a tile, then its new place. Or hold and drag it.")
        hideText: qsTr("Hide")
        hiddenText: qsTr("Hidden")
        onSizeAsked: (key, size) => arrangement.setSize(key, size)
        onHideAsked: key => arrangement.hide(key)
        onShowAsked: key => arrangement.show(key)
    }
    KanteButton {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        visible: view.arranging
        text: qsTr("Done")
        emphasis: KanteButton.Emphasis.Primary
        objectName: "done"
        onClicked: view.settle()
    }
}
