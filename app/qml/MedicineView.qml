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
        return joined([dose.amount, dose.day, taken])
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
            text: medications.known ? qsTr("HealthLog's daily plan has no dose for today.") : qsTr("Kladde does not have all of today's doses.")
        }
        Repeater {
            model: medications.today

            KanteListRow {
                required property var modelData
                Layout.fillWidth: true
                leadingText: modelData.time
                text: modelData.name
                subtitle: view.underDose(modelData)
                overflow: KanteListRow.Overflow.Wrap
                focusOnClick: false
                trailing: KantePill {
                    status: view.mark(modelData.state)
                    text: view.word(modelData.state)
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

            KanteListRow {
                required property var modelData
                Layout.fillWidth: true
                text: view.joined([modelData.name, modelData.amount])
                subtitle: view.joined([view.plan(modelData), modelData.last.length > 0 ? qsTr("last: %1").arg(modelData.last) : "",
                                       view.adherence(modelData), view.supply(modelData)])
                overflow: KanteListRow.Overflow.Wrap
                focusOnClick: false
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
