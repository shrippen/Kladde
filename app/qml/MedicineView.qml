import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// Medication (Lastenheft LF-50): today's doses by time, then every medication with its next
// and last dose, how much of the plan was taken, and what is left. Kladde judges none of it.
QQC2.ScrollView {
    id: view
    contentWidth: availableWidth
    readonly property DoseChoice choice: DoseChoice {}

    // The dose dealt with meanwhile takes its form along.
    Connections {
        target: medications
        function onChanged() {
            const key = view.choice.key
            if (!medications.today.some(d => d.open && d.id + d.slot === key) && !medications.list.some(m => m.takable && m.id === key)) {
                view.choice.close()
            }
        }
    }

    // Android's Back key: the form first; false: nothing was open.
    function back() {
        return choice.close()
    }
    function mark(state) {
        switch (state) {
        case EntryKind.Due: return KantePill.State.Review
        case EntryKind.Overdue: return KantePill.State.Locked
        case EntryKind.Taken: return KantePill.State.Done
        case EntryKind.Missed: return KantePill.State.Failed
        }
        return KantePill.State.Off
    }
    function word(state) {
        switch (state) {
        case EntryKind.Due: return qsTr("due")
        case EntryKind.Overdue: return qsTr("late")
        case EntryKind.Taken: return qsTr("taken")
        case EntryKind.Skipped: return qsTr("skipped")
        case EntryKind.Missed: return qsTr("missed")
        }
        return qsTr("later")
    }
    function joined(parts) {
        return parts.filter(part => part.length > 0).join(" · ")
    }
    function underDose(dose) {
        const taken = dose.taken.length === 0 ? "" : dose.late ? qsTr("taken late, %1").arg(dose.taken) : qsTr("taken %1").arg(dose.taken)
        return joined([dose.amount, dose.day, taken, dose.waits ? qsTr("waits") : ""])
    }
    function adherence(m) {
        return joined([m.week < 0 ? "" : qsTr("7 days: %1%").arg(m.week), m.month < 0 ? "" : qsTr("30 days: %1%").arg(m.month)])
    }
    function supply(m) {
        const left = m.days >= 0 ? qsTr("Supply for %1 days").arg(m.days) : m.doses >= 0 ? qsTr("Doses left: %1").arg(m.doses) : ""
        return m.low ? qsTr("%1, running low").arg(left) : left
    }
    function plan(m) {
        return !m.active ? qsTr("not active") : m.asNeeded ? qsTr("as needed") : m.next.length > 0 ? qsTr("next: %1").arg(m.next) : ""
    }

    KantePullToRefresh {
        parent: view
        anchors.fill: parent
        z: 10
        flickable: view.contentItem as Flickable
        busy: medications.loading
        onRefreshRequested: medications.reload()
    }

    ColumnLayout {
        width: view.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: medications.list.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
            visible: medications.error.length > 0
            text: medications.error
        }
        KanteLoader {
            Layout.alignment: Qt.AlignHCenter
            visible: medications.loading && medications.list.length === 0
        }
        KanteEmptyState {
            Layout.fillWidth: true
            visible: !medications.loading && medications.error.length === 0 && medications.list.length === 0
            title: qsTr("No medication yet")
            text: qsTr("Add one in HealthLog; it appears here.")
        }

        KanteSectionLabel {
            visible: medications.list.length > 0
            text: qsTr("Today")
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: medications.list.length > 0 && !medications.loading && (!medications.known || medications.today.length === 0)
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: medications.known ? qsTr("Nothing open in HealthLog's daily plan for today.") : qsTr("Kladde does not have all of today's doses.")
        }
        Repeater {
            model: medications.today

            ColumnLayout {
                id: dose
                required property var modelData
                readonly property string key: modelData.id + modelData.slot
                readonly property bool now: modelData.state === EntryKind.Due || modelData.state === EntryKind.Overdue
                Layout.fillWidth: true

                KanteListRow {
                    Layout.fillWidth: true
                    leadingText: dose.modelData.time
                    text: dose.modelData.name
                    subtitle: view.underDose(dose.modelData)
                    overflow: KanteListRow.Overflow.Wrap
                    focusOnClick: false
                    onClicked: if (dose.modelData.open) { view.choice.toggle(dose.key) }
                    trailing: Row {
                        spacing: Kirigami.Units.smallSpacing
                        KantePill {
                            anchors.verticalCenter: parent.verticalCenter
                            status: view.mark(dose.modelData.state)
                            text: view.word(dose.modelData.state)
                        }
                        KanteToolButton {
                            icon.name: "checkmark"
                            text: qsTr("Taken now")
                            display: QQC2.AbstractButton.IconOnly
                            visible: dose.now
                            onClicked: medications.take(dose.modelData.id, dose.modelData.slot)
                        }
                    }
                }
                Loader {
                    Layout.fillWidth: true
                    active: dose.modelData.open && view.choice.key === dose.key
                    visible: active
                    sourceComponent: DoseForm {
                        choice: view.choice
                        medication: dose.modelData.id
                        slot: dose.modelData.slot
                    }
                }
            }
        }

        QQC2.Label {
            objectName: "outside"
            Layout.fillWidth: true
            visible: medications.known && medications.outside.length > 0
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: qsTr("Outside the daily plan, due by today: %1. See below.").arg(medications.outside.join(", "))
        }

        KanteSectionLabel {
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: medications.list.length > 0
            text: qsTr("Medication")
        }
        Repeater {
            model: medications.list

            ColumnLayout {
                id: listed
                required property var modelData
                Layout.fillWidth: true

                KanteListRow {
                    readonly property var about: listed.modelData
                    Layout.fillWidth: true
                    text: view.joined([about.name, about.amount])
                    subtitle: view.joined([view.plan(about), about.last.length > 0 ? qsTr("last: %1").arg(about.last) : "",
                                           view.adherence(about), view.supply(about)])
                    overflow: KanteListRow.Overflow.Wrap
                    focusOnClick: false
                    onClicked: if (about.takable) { view.choice.toggle(about.id) }
                }
                Loader {
                    Layout.fillWidth: true
                    active: listed.modelData.takable && view.choice.key === listed.modelData.id
                    visible: active
                    sourceComponent: DoseForm {
                        choice: view.choice
                        medication: listed.modelData.id
                    }
                }
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: medications.list.length > 0
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("Kladde shows the plan in HealthLog. It is no medical device and gives no advice on doses.")
        }
    }
}
