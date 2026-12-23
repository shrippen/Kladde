import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core
import "Metrics.js" as Metrics

// More: the background sync (Lastenheft LF-11, LF-13, LF-24): what ran when, what waits, what went
// wrong, and the switches for it; HealthLog's modules (LF-07); the server and the account.
QQC2.ScrollView {
    id: view
    contentWidth: availableWidth

    function when(t) {
        return isNaN(t) ? qsTr("never") : t.toLocaleString(Qt.locale(), Locale.ShortFormat)
    }

    // One kind's line: "Last value 1.12.26, 07:30 · 12 waiting · No connection to the server."
    function kindLine(kind) {
        return [qsTr("Last value %1").arg(when(kind.lastSeen)), kind.waiting > 0 ? qsTr("%1 waiting").arg(kind.waiting) : "",
                kind.silent ? qsTr("silent for two days") : "", kind.error].filter(part => part.length > 0).join(" · ")
    }

    // What may have changed elsewhere: apps in Health Connect, modules on the web.
    // The server's version is asked for until it is good.
    function load() {
        sync.loadApps()
        modules.reload()
        if (account.serverVersion.length === 0 || account.serverTooOld.length > 0) {
            account.checkServer()
        }
    }

    Component.onCompleted: {
        sync.refresh()
        if (visible) {
            load()
        }
    }
    // The tabs create every page at the start: read Health Connect only once shown.
    onVisibleChanged: {
        if (visible) {
            load()
        }
    }

    // One kind's apps, first wins an overlap; moved with the arrows. Two apps at the least,
    // one alone has nothing to win against.
    component AppOrder: ColumnLayout {
        id: order
        property string title
        property var apps: []
        property int kind

        visible: apps.length > 1
        spacing: 0

        KanteSectionLabel {
            text: order.title
        }
        Repeater {
            model: order.apps
            KanteListRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                leadingText: index + 1
                text: modelData.label
                subtitle: modelData.app
                focusOnClick: false
                // The slot stacks its items; side by side in a row.
                trailing: Row {
                    KanteToolButton {
                        icon.name: "go-up"
                        text: qsTr("Up")
                        display: QQC2.AbstractButton.IconOnly
                        enabled: index > 0
                        onClicked: sync.moveApp(order.kind, index, index - 1)
                    }
                    KanteToolButton {
                        icon.name: "go-down"
                        text: qsTr("Down")
                        display: QQC2.AbstractButton.IconOnly
                        enabled: index < order.apps.length - 1
                        onClicked: sync.moveApp(order.kind, index, index + 1)
                    }
                }
            }
        }
    }

    ColumnLayout {
        width: view.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

        KanteHeading {
            level: 4
            text: qsTr("Watch sync")
        }
        KanteStatusLight {
            Layout.fillWidth: true
            visible: !sync.available
            status: KanteStatusLight.State.Off
            name: qsTr("Health Connect")
            detail: sync.reason
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: sync.available
            spacing: Kirigami.Units.largeSpacing

            // In full: a tile's line is cut.
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: !sync.permitted || sync.lastError.length > 0
                type: sync.permitted ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                text: sync.permitted ? sync.lastError : qsTr("No access to the watch's data")
            }
            KanteBento {
                Layout.fillWidth: true

                KanteBentoTile {
                    key: "sync"
                    columnSpan: 2
                    icon.name: "view-refresh"
                    text: qsTr("Sync now")
                    enabled: sync.permitted && !sync.running
                    figure: sync.uploaded
                    unit: qsTr("values in the last run")
                    tier: !sync.permitted ? KanteBentoTile.Tier.Bad
                        : sync.lastError.length > 0 ? KanteBentoTile.Tier.Check : KanteBentoTile.Tier.Good
                    hint: sync.running ? qsTr("Running …") : qsTr("Last upload %1").arg(view.when(sync.lastSuccess))
                    onClicked: sync.syncNow()
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font: KanteStyle.smallFont
                color: KanteStyle.mutedTextColor
                text: qsTr("Last run %1 · waiting: %2").arg(view.when(sync.lastRun)).arg(sync.pending)
            }
            KanteButton {
                visible: !sync.complete
                text: sync.permitted ? qsTr("Allow more kinds") : qsTr("Allow access")
                emphasis: KanteButton.Emphasis.Primary
                onClicked: sync.requestPermissions()
            }
            KanteStatusLight {
                Layout.fillWidth: true
                visible: sync.silentKinds.length > 0
                status: KanteStatusLight.State.Warn
                name: qsTr("Silent for two days")
                detail: sync.silentKinds.map(Metrics.title).join(", ")
            }
            KanteButton {
                visible: !sync.notifies
                text: qsTr("Allow notifications")
                onClicked: sync.requestNotifications()
            }
            KanteSectionLabel {
                visible: sync.kinds.length > 0
                text: qsTr("By kind")
            }
            Repeater {
                model: sync.kinds
                KanteListRow {
                    required property var modelData
                    Layout.fillWidth: true
                    text: Metrics.title(modelData.kind)
                    subtitle: view.kindLine(modelData)
                    overflow: KanteListRow.Overflow.Wrap
                    focusOnClick: false
                }
            }
            KanteSettingRow {
                Layout.fillWidth: true
                title: qsTr("Every")
                hint: qsTr("Minutes between background runs; Android allows %1 at the least.").arg(sync.intervalMin)
                KanteSpinBox {
                    from: sync.intervalMin
                    to: sync.intervalMax
                    stepSize: sync.intervalStep
                    value: sync.intervalMinutes
                    onValueModified: sync.intervalMinutes = value
                }
            }
            KanteSettingRow {
                Layout.fillWidth: true
                title: qsTr("Days to read back")
                hint: qsTr("On the first run and after reading again.")
                KanteSpinBox {
                    from: sync.backfillMin
                    to: sync.backfillMax
                    value: sync.backfillDays
                    onValueModified: sync.backfillDays = value
                }
            }
            KanteButton {
                text: qsTr("Read everything again")
                onClicked: sync.resync()
            }

            KanteHeading {
                level: 4
                visible: sleepOrder.visible || workoutOrder.visible || readingOrder.visible
                text: qsTr("App order")
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: sleepOrder.visible || workoutOrder.visible || readingOrder.visible
                wrapMode: Text.Wrap
                color: KanteStyle.mutedTextColor
                text: qsTr("Where two apps wrote the same night, training or reading, the upper one's goes to HealthLog. Applies to what begins from now on; what was before keeps the order it was sent by.")
            }
            AppOrder {
                id: sleepOrder
                Layout.fillWidth: true
                title: qsTr("Sleep")
                apps: sync.sleepApps
                kind: SyncBridge.Sleep
            }
            AppOrder {
                id: workoutOrder
                Layout.fillWidth: true
                title: qsTr("Trainings")
                apps: sync.workoutApps
                kind: SyncBridge.Workouts
            }
            AppOrder {
                id: readingOrder
                Layout.fillWidth: true
                title: qsTr("Weight and other single readings")
                apps: sync.readingApps
                kind: SyncBridge.Readings
            }
        }

        KanteHeading {
            level: 4
            text: qsTr("Modules")
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: qsTr("What you switch off disappears here and in HealthLog, on every device. Your values stay.")
        }
        Repeater {
            model: modules.list
            KanteSettingRow {
                id: module
                required property var modelData
                Layout.fillWidth: true
                title: Metrics.title(modelData.key)
                KanteSwitch {
                    checked: module.modelData.on
                    enabled: !modules.busy
                    Accessible.name: module.title
                    onToggled: checked ? modules.turnOn(module.modelData.module)
                                       : modules.turnOff(module.modelData.module)
                }
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: modules.error.length > 0
            text: modules.error
        }

        KanteHeading {
            level: 4
            text: qsTr("Account")
        }
        KanteStatusLight {
            Layout.fillWidth: true
            status: account.serverTooOld.length > 0 ? KanteStatusLight.State.Warn : KanteStatusLight.State.Ok
            name: account.username
            detail: account.serverVersion.length > 0 ? qsTr("%1 · HealthLog %2").arg(account.server).arg(account.serverVersion)
                                                     : account.server
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            visible: account.serverTooOld.length > 0
            text: account.serverTooOld
        }
        KanteButton {
            text: qsTr("Sign out")
            emphasis: KanteButton.Emphasis.Destructive
            enabled: !signOutDialog.asking
            onClicked: signOutDialog.ask()
        }
    }

    // Signing out deletes what waits (NF-02): not without a word.
    KanteDialog {
        id: signOutDialog

        // The queue is read first: a run in the background may have filled it since.
        property bool asking: false
        // Both as of the tap: what waits may be sent while the dialog is open.
        property bool entriesWait: false
        property string question: ""

        function ask() {
            asking = true
            sync.refresh()
        }

        function answer(queue) {
            asking = false
            entriesWait = entry.open.length > 0 || entry.locked || entry.lost
            question = [entriesText(), syncText(queue)].filter(t => t.length > 0).join("\n\n")
            if (question.length > 0) {
                open()
            } else {
                account.logout()
            }
        }

        function entriesText() {
            if (!entriesWait) {
                return ""
            }
            if (entry.locked || entry.lost) {
                return qsTr("Entries or changes that are not in HealthLog yet may lie here, but cannot be read right now. Signing out deletes them from this device.")
            }
            return entry.open.length === 1
                ? qsTr("An entry or a change is not in HealthLog yet. Signing out deletes it from this device.")
                : qsTr("%1 entries and changes are not in HealthLog yet. Signing out deletes them from this device.").arg(entry.open.length)
        }

        // Queued deletions count too: only what goes from this device is said.
        function syncText(queue) {
            if (queue === SyncBridge.Unreadable) {
                return qsTr("Changes from Health Connect may still wait here, but the queue cannot be read right now. Signing out drops them from this device.")
            }
            return sync.pending > 0
                ? qsTr("Changes from Health Connect that are not in HealthLog yet: %1. Signing out drops them from this device.").arg(sync.pending)
                : ""
        }

        parent: QQC2.Overlay.overlay
        anchors.centerIn: parent
        size: KanteDialog.Size.Small
        destructive: true
        modal: true
        title: qsTr("Sign out?")
        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        acceptText: entriesWait ? qsTr("Sign out and delete") : qsTr("Sign out")
        onAccepted: account.logout()

        QQC2.Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: signOutDialog.question
        }

        Connections {
            target: sync
            enabled: signOutDialog.asking
            function onRefreshed(queue) { signOutDialog.answer(queue) }
        }
    }
}
