import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// A new pack of the supply, or how many are left in one (Lastenheft LF-55).
QQC2.ScrollView {
    id: form
    // Of packs.rows; null: a new one.
    required property var pack
    // Of SupplyView.
    required property var kinds
    signal done()

    readonly property bool isNew: pack === null
    // Said only once saving was tried: an empty form is no mistake.
    property bool tried: false
    // From the list, with an answer of HealthLog.
    readonly property bool gone: !isNew && !packs.rows.some(p => p.id === pack.id)
    // Asked anew with every edit, and when the pack is gone.
    readonly property string fault: untilField.invalid ? qsTr("The day is not a date.")
        : gone ? qsTr("This pack is no longer in HealthLog.")
        : isNew ? packs.addFault(countField.text) : packs.countFault(pack.id, countField.text)

    contentWidth: availableWidth

    function save() {
        untilField.commit()
        tried = true
        if (fault.length > 0) {
            return
        }
        const saved = isNew ? packs.add(kinds[kindField.currentIndex].value, countField.text, untilField.date)
            : packs.count(pack.id, countField.text)
        if (saved) {
            done()
        }
    }
    Component.onCompleted: {
        if (!isNew) {
            countField.text = pack.left
        }
    }

    ColumnLayout {
        width: form.availableWidth - 2 * Kirigami.Units.largeSpacing
        x: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            KanteToolButton {
                icon.name: "go-previous"
                text: qsTr("Back")
                display: QQC2.AbstractButton.IconOnly
                onClicked: form.done()
            }
            KanteHeading {
                Layout.fillWidth: true
                level: 4
                text: form.isNew ? qsTr("Add a pack") : qsTr("Count the pack")
            }
        }
        KanteSectionLabel { text: form.isNew ? qsTr("Number in it") : qsTr("Number left") }
        KanteTextField {
            id: countField
            objectName: "count"
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            Accessible.name: form.isNew ? qsTr("Number in it") : qsTr("Number left")
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: form.isNew ? qsTr("In tablets, puffs or ampoules.")
                : qsTr("Count it once the doses taken so far are recorded: one recorded later is taken off as well.")
        }
        KanteSectionLabel {
            visible: form.isNew
            text: qsTr("Kind")
        }
        KanteComboBox {
            id: kindField
            objectName: "kind"
            Layout.fillWidth: true
            visible: form.isNew
            model: form.kinds.map(k => k.text)
            Accessible.name: qsTr("Kind")
        }
        KanteSectionLabel {
            visible: form.isNew
            text: qsTr("Expires")
        }
        KanteDateField {
            id: untilField
            objectName: "until"
            Layout.fillWidth: true
            visible: form.isNew
            Accessible.name: qsTr("Expires")
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: form.isNew
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("From that day on HealthLog no longer counts an open pack; one never opened it goes on counting. A pen or an ampoule expires 30 days after it was opened, if that is earlier. Empty: unknown.")
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: (form.tried || form.gone) && form.fault.length > 0
            text: form.fault
        }
        KanteButton {
            objectName: "savePack"
            Layout.fillWidth: true
            text: qsTr("Save")
            emphasis: KanteButton.Emphasis.Primary
            onClicked: form.save()
        }
        KanteButton {
            objectName: "removePack"
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: !form.isNew
            text: qsTr("Delete the pack")
            onClicked: {
                packs.remove(form.pack.id)
                form.done()
            }
        }
    }
}
