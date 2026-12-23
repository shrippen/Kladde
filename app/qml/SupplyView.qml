import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// The supply of a medication (Lastenheft LF-55): what is left, pack by pack. Tapping a pack
// opens its form to count it anew or to delete it.
Item {
    id: view
    // Units one dose takes; empty: not the same at all times.
    property string perDose: ""
    signal done()

    readonly property var kinds: [
        { value: EntryKind.Blister, text: qsTr("Blister pack") },
        { value: EntryKind.Bottle, text: qsTr("Bottle") },
        { value: EntryKind.Pen, text: qsTr("Pen") },
        { value: EntryKind.Ampoule, text: qsTr("Ampoule or vial") },
        { value: EntryKind.Inhaler, text: qsTr("Inhaler") },
        { value: EntryKind.OtherPack, text: qsTr("Other") }
    ]
    // The form is open; with a pack of the list, or for a new one.
    property bool editing: false
    property var edited: null

    // Android's Back key: the form first; false: the list is what is shown.
    function back() {
        const was = editing
        editing = false
        return was
    }
    function edit(pack) {
        edited = pack
        editing = true
    }
    function standing(state) {
        switch (state) {
        case EntryKind.Opened:
            return qsTr("open")
        case EntryKind.Expired:
            return qsTr("expired")
        case EntryKind.UsedUp:
            return qsTr("used up")
        }
        return qsTr("not opened")
    }
    function amount(pack) {
        return pack.left.length === 0 ? qsTr("number unknown")
            : pack.size.length === 0 ? qsTr("%1 left").arg(pack.left)
            : qsTr("%1 of %2 left").arg(pack.left).arg(pack.size)
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: !view.editing
        clip: true
        model: packs.rows

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                KanteToolButton {
                    icon.name: "go-previous"
                    text: qsTr("Back")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: view.done()
                }
                KanteHeading {
                    Layout.fillWidth: true
                    level: 4
                    text: qsTr("Supply")
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: packs.rows.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: packs.error.length > 0
                text: packs.error
            }
            QQC2.Label {
                objectName: "left"
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: packs.rows.length > 0 && packs.left.length > 0
                wrapMode: Text.Wrap
                text: qsTr("%1 left to take").arg(packs.left)
            }
            QQC2.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: packs.rows.length > 0
                wrapMode: Text.Wrap
                font: KanteStyle.smallFont
                color: KanteStyle.mutedTextColor
                text: view.perDose.length > 0 ? qsTr("HealthLog takes %1 off for every dose. How many is set there.").arg(view.perDose)
                    : qsTr("HealthLog takes every dose off. How many is set there.")
            }
            KanteEmptyState {
                Layout.fillWidth: true
                visible: !packs.loading && packs.rows.length === 0 && packs.error.length === 0
                title: qsTr("No supply yet")
                text: qsTr("Add the pack you take from. HealthLog then says how long it lasts.")
            }
            KanteButton {
                objectName: "addPack"
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.smallSpacing
                text: qsTr("Add a pack")
                onClicked: view.edit(null)
            }
        }
        delegate: KanteListRow {
            required property var modelData
            width: list.width
            text: view.kinds.find(k => k.value === modelData.kind).text + " · " + view.amount(modelData)
            subtitle: [modelData.over && modelData.state === EntryKind.Expired && modelData.until.length > 0 ? "" : view.standing(modelData.state),
                       modelData.until.length === 0 ? "" : (modelData.over ? qsTr("expired on %1") : qsTr("expires %1")).arg(modelData.until),
                       modelData.waits ? qsTr("waits") : ""].filter(part => part.length > 0).join(" · ")
            overflow: KanteListRow.Overflow.Wrap
            focusOnClick: false
            // On its way to HealthLog: it is taken back on the Log page.
            enabled: modelData.id.length > 0
            onClicked: view.edit(modelData)
        }
        footer: KanteLoader {
            x: (list.width - width) / 2
            visible: packs.loading
        }
    }

    Loader {
        anchors.fill: parent
        active: view.editing
        visible: active
        sourceComponent: PackForm {
            pack: view.edited
            kinds: view.kinds
            onDone: view.back()
        }
    }
}
