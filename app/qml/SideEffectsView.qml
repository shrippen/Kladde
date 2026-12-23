import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// The side effects noted for a medication (Lastenheft LF-56), the latest first. Tapping one
// opens it to delete it.
Item {
    id: view
    signal done()

    // The form is open; with a row of the list, or for a new one.
    property bool editing: false
    property var edited: null

    // Android's Back key: the form first; false: the list is what is shown.
    function back() {
        const was = editing
        editing = false
        return was
    }
    function edit(row) {
        edited = row
        editing = true
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: !view.editing
        clip: true
        model: sideEffects.rows
        // A new answer must not throw the reader back to the top.
        property real kept: -Infinity
        onMovementEnded: kept = contentY
        onModelChanged: Qt.callLater(() => contentY = Math.max(originY, Math.min(kept, originY + contentHeight - height)))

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
                    text: qsTr("Side effects")
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: sideEffects.rows.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: sideEffects.error.length > 0
                text: sideEffects.error
            }
            KanteEmptyState {
                Layout.fillWidth: true
                visible: !sideEffects.loading && sideEffects.rows.length === 0 && sideEffects.error.length === 0
                title: qsTr("No side effects noted")
                text: qsTr("What you note here you can show at your next visit to the doctor.")
            }
            KanteButton {
                objectName: "addEffect"
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.smallSpacing
                text: qsTr("Note a side effect")
                onClicked: view.edit(null)
            }
        }
        delegate: KanteListRow {
            required property var modelData
            width: list.width
            text: modelData.symptom + " · " + modelData.severity
            subtitle: [modelData.when, modelData.note, modelData.waits ? qsTr("waits") : ""].filter(part => part.length > 0).join(" · ")
            overflow: KanteListRow.Overflow.Wrap
            focusOnClick: false
            // On its way to HealthLog: it is taken back on the Log page.
            enabled: modelData.id.length > 0
            onClicked: view.edit(modelData)
        }
        footer: ColumnLayout {
            width: list.width
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                visible: sideEffects.loading
            }
            QQC2.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: sideEffects.full
                wrapMode: Text.Wrap
                font: KanteStyle.smallFont
                color: KanteStyle.mutedTextColor
                text: qsTr("The latest %1 are shown.").arg(sideEffects.atOnce)
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: view.editing
        visible: active
        sourceComponent: SideEffectForm {
            effect: view.edited
            onDone: view.back()
        }
    }
}
