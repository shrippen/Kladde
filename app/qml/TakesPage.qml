import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// What HealthLog has recorded of one medication (Lastenheft LF-51): tapping a dose opens its
// form to correct the time or to remove it. On top the ways to change the medication (LF-54) and
// to its supply (LF-55), its side effects and its calendar (LF-56).
Kirigami.Page {
    id: page
    title: about ? [about.name, about.amount].filter(part => part.length > 0).join(" ") : takes.name
    padding: 0

    // The row whose form is open.
    property var edited: null
    // The medication itself; null: not in the list.
    readonly property var about: medications.list.find(m => m.id === takes.medication) ?? null
    // What is shown in place of the doses: one of `views`; empty: nothing.
    property string shown: ""
    readonly property var views: ({ medication: medicationView, supply: supplyView, effects: effectsView, calendar: calendarView })
    // Saving or removing found it changed meanwhile.
    property bool gone: false
    // The time in the form can be saved; asked anew with every edit.
    property bool past: false
    property bool touched: false
    // The dose of the plan stays the same with the time in the form.
    property bool keeps: false

    // Another medication chosen beside this page (a wide window): its form goes.
    Connections {
        target: takes
        function onOpened() {
            page.edited = null
            page.shown = ""
        }
    }

    // Android's Back key: the form first; false: the list is what is shown.
    function back() {
        if ((shown === "supply" || shown === "effects") && other.item.back()) {
            return true
        }
        const was = edited !== null || shown.length > 0
        edited = null
        shown = ""
        return was
    }
    function edit(row) {
        time.show(row.at)
        past = takes.isPast(row.at)
        keeps = takes.keepsDose(row.id, row.at)
        gone = false
        touched = false
        edited = row
    }
    // Closes the form if it was `done`; else it stays, with what was typed.
    function settle(done) {
        gone = !done
        if (done) {
            back()
        }
    }
    function under(row) {
        return [row.skipped ? qsTr("skipped") : qsTr("taken"), row.amount,
                row.planned.length > 0 ? qsTr("planned: %1").arg(row.planned) : "",
                row.automatic ? qsTr("recorded automatically") : "", row.waits ? qsTr("waits") : ""]
            .filter(part => part.length > 0).join(" · ")
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: page.edited === null && page.shown.length === 0
        clip: true
        model: takes.rows
        // A new answer must not throw the reader back to the top.
        property real kept: 0
        onMovementEnded: kept = contentY
        onModelChanged: Qt.callLater(() => contentY = Math.min(kept, Math.max(0, contentHeight - height)))

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.smallSpacing

            Flow {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: Kirigami.Units.smallSpacing
                Layout.maximumWidth: list.width
                visible: page.about !== null
                spacing: Kirigami.Units.smallSpacing
                KanteButton {
                    objectName: "change"
                    text: qsTr("Change the medication")
                    onClicked: page.shown = "medication"
                }
                KanteButton {
                    objectName: "calendar"
                    text: qsTr("Calendar")
                    onClicked: {
                        doseCalendar.open(takes.medication)
                        page.shown = "calendar"
                    }
                }
                KanteButton {
                    objectName: "supply"
                    text: qsTr("Supply")
                    onClicked: {
                        packs.open(takes.medication, page.title)
                        page.shown = "supply"
                    }
                }
                KanteButton {
                    objectName: "effects"
                    text: qsTr("Side effects")
                    onClicked: {
                        sideEffects.open(takes.medication, page.title)
                        page.shown = "effects"
                    }
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: takes.rows.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: takes.error.length > 0
                text: takes.error
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: takes.unsure
                text: qsTr("HealthLog has yet to say to which dose a correction belongs. Until then no other dose here can be changed.")
            }
            KanteButton {
                Layout.alignment: Qt.AlignHCenter
                visible: takes.unsure && !takes.loading
                text: qsTr("Try again")
                onClicked: takes.reload()
            }
            KanteEmptyState {
                Layout.fillWidth: true
                visible: !takes.loading && takes.rows.length === 0 && takes.error.length === 0
                title: qsTr("No doses recorded yet")
            }
        }
        delegate: KanteListRow {
            required property var modelData
            width: list.width
            text: modelData.when
            subtitle: page.under(modelData)
            overflow: KanteListRow.Overflow.Wrap
            focusOnClick: false
            // On its way to HealthLog: it is taken back on the Log page. Or a correction is.
            enabled: modelData.id.length > 0
            onClicked: page.edit(modelData)
        }
        footer: ColumnLayout {
            width: list.width
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: takes.loading
            }
            KanteButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: takes.more && !takes.loading
                text: qsTr("Older doses")
                onClicked: takes.loadMore()
            }
        }
    }

    Loader {
        id: other
        anchors.fill: parent
        active: page.shown.length > 0
        visible: active
        sourceComponent: page.views[page.shown] ?? null
    }
    Component {
        id: medicationView
        MedicationForm {
            medication: takes.medication
            onDone: page.back()
        }
    }
    Component {
        id: supplyView
        SupplyView {
            perDose: page.about ? page.about.perDose : ""
            onDone: page.back()
        }
    }
    Component {
        id: effectsView
        SideEffectsView {
            onDone: page.back()
        }
    }
    Component {
        id: calendarView
        DoseCalendarView {
            onDone: page.back()
        }
    }

    QQC2.ScrollView {
        id: formView
        anchors.fill: parent
        visible: page.edited !== null
        contentWidth: availableWidth

        ColumnLayout {
            width: formView.availableWidth - 2 * Kirigami.Units.largeSpacing
            x: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                KanteToolButton {
                    icon.name: "go-previous"
                    text: qsTr("Back")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.back()
                }
                KanteHeading {
                    Layout.fillWidth: true
                    level: 4
                    text: qsTr("Correct the dose")
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font: KanteStyle.smallFont
                color: KanteStyle.mutedTextColor
                text: page.edited ? page.under(page.edited) : ""
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                visible: page.gone
                text: qsTr("This dose has changed meanwhile. Nothing was saved; open it again.")
            }
            KanteSectionLabel { text: qsTr("Taken at") }
            WhenFields {
                id: time
                Layout.fillWidth: true
                onEdited: {
                    page.touched = true
                    page.past = takes.isPast(when())
                    page.keeps = takes.keepsDose(page.edited.id, when())
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: KanteStyle.mutedTextColor
                text: !page.past ? qsTr("This time has not come yet.")
                    : page.keeps ? qsTr("It stays with its planned dose.")
                    : qsTr("HealthLog looks which planned dose this time belongs to.")
            }
            KanteButton {
                objectName: "save"
                Layout.fillWidth: true
                text: page.edited !== null && page.edited.skipped ? qsTr("Save as taken") : qsTr("Save")
                emphasis: KanteButton.Emphasis.Primary
                enabled: time.complete && page.past && (page.touched || page.edited !== null && page.edited.skipped)
                onClicked: page.settle(takes.change(page.edited.id, time.when()))
            }
            KanteButton {
                objectName: "remove"
                Layout.fillWidth: true
                text: qsTr("Delete")
                onClicked: page.settle(takes.remove(page.edited.id))
            }
        }
    }
}
