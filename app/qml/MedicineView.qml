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
    signal openTakes(string id, string name)
    readonly property DoseChoice choice: DoseChoice {}

    // The form of a new one is open.
    property bool adding: false

    // Android's Back key: the form first; false: nothing was open.
    function back() {
        const was = adding
        adding = false
        return was || choice.close()
    }
    function joined(parts) {
        return parts.filter(part => part.length > 0).join(" · ")
    }
    function adherence(m) {
        return joined([m.week < 0 ? "" : qsTr("7 days: %1%").arg(m.week), m.month < 0 ? "" : qsTr("30 days: %1%").arg(m.month)])
    }
    function supply(m) {
        const left = m.days >= 0 ? qsTr("Supply for %1 days").arg(m.days) : m.doses >= 0 ? qsTr("Doses left: %1").arg(m.doses) : ""
        return m.low ? qsTr("%1, running low").arg(left) : left
    }
    function plan(m) {
        return m.paused ? qsTr("paused") : !m.active ? qsTr("ended") : m.asNeeded ? qsTr("as needed") : m.next.length > 0 ? qsTr("next: %1").arg(m.next) : ""
    }

    KantePullToRefresh {
        parent: view
        anchors.fill: parent
        z: 10
        flickable: view.contentItem as Flickable
        visible: !view.adding
        busy: medications.loading
        onRefreshRequested: medications.reload()
    }

    // Over the page, which keeps its place.
    Loader {
        parent: view
        anchors.fill: parent
        active: view.adding
        sourceComponent: NewMedicationForm {
            onDone: view.adding = false
        }
    }

    ColumnLayout {
        visible: !view.adding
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
            text: qsTr("Add one here or in HealthLog.")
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

            DoseRow {
                Layout.fillWidth: true
                choice: view.choice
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
                    subtitle: view.joined([view.plan(about), about.active && about.until.length > 0 ? qsTr("until %1").arg(about.until) : "",
                                           about.waits ? qsTr("change waits") : "", about.last.length > 0 ? qsTr("last: %1").arg(about.last) : "",
                                           view.adherence(about), view.supply(about)])
                    overflow: KanteListRow.Overflow.Wrap
                    focusOnClick: false
                    onClicked: if (about.takable) { view.choice.toggle(about.id) }
                    trailing: KanteToolButton {
                        icon.name: "view-calendar-list"
                        text: qsTr("Recorded doses, change")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: view.openTakes(listed.modelData.id, [listed.modelData.name, listed.modelData.amount].filter(part => part.length > 0).join(" "))
                    }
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
            objectName: "added"
            Layout.fillWidth: true
            visible: medications.added.length > 0
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: qsTr("New, not in HealthLog yet: %1").arg(medications.added.join(", "))
        }
        KanteButton {
            objectName: "add"
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.largeSpacing
            text: qsTr("Add a medication")
            onClicked: view.adding = true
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
