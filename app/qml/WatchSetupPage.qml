import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// The setup after a sign-in (Lastenheft LF-04): access to the watch's data, notifications, how
// far to read back. All of it may be skipped; More has it too. It comes with the sign-in, not
// by a mark: closed half way, the app opens without it.
Kirigami.ScrollablePage {
    id: page
    title: qsTr("Set up the phone")

    signal finished()

    // Android's Back key: skipping is leaving the page.
    function back() {
        return false
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        SetupSteps {
            Layout.fillWidth: true
            current: !sync.permitted ? 2 : !sync.notifies ? 3 : 4
            reached: sync.notifies ? [3] : []
        }

        KanteHeading {
            level: 4
            text: qsTr("Health Connect")
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: sync.available ? qsTr("Kladde reads what the watch and other apps wrote there and sends it to your HealthLog. It writes nothing.")
                                 : sync.reason
        }
        KanteButton {
            Layout.fillWidth: true
            visible: sync.available
            enabled: !sync.complete
            emphasis: sync.permitted ? KanteButton.Emphasis.Normal : KanteButton.Emphasis.Primary
            text: sync.complete ? qsTr("Access allowed") : sync.permitted ? qsTr("Allow more kinds") : qsTr("Allow access")
            onClicked: sync.requestPermissions()
        }

        KanteHeading {
            level: 4
            text: qsTr("Notifications")
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("When the sync stands still. Later also for doses and measurements that are due.")
        }
        KanteButton {
            Layout.fillWidth: true
            enabled: !sync.notifies
            text: sync.notifies ? qsTr("Notifications allowed") : qsTr("Allow notifications")
            onClicked: sync.requestNotifications()
        }

        KanteHeading {
            level: 4
            visible: sync.available
            text: qsTr("Look back")
        }
        KanteSettingRow {
            Layout.fillWidth: true
            visible: sync.available
            title: qsTr("Days to read back")
            hint: qsTr("How much of what is there already goes to HealthLog.")
            KanteSpinBox {
                from: sync.backfillMin
                to: sync.backfillMax
                value: sync.backfillDays
                onValueModified: sync.readBack(value)
            }
        }

        KanteButton {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            emphasis: sync.permitted ? KanteButton.Emphasis.Primary : KanteButton.Emphasis.Normal
            text: sync.permitted ? qsTr("Done") : qsTr("Skip")
            onClicked: {
                if (sync.permitted) {
                    sync.syncNow()
                }
                page.finished()
            }
        }
    }
}
