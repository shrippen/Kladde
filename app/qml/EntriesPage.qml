import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// What HealthLog has of one kind, entry by entry (Lastenheft LF-60): tapping one opens its
// form to change or delete it. What was deleted here can be brought back.
Kirigami.Page {
    id: page
    title: words.of(entries.kind).label
    padding: 0

    readonly property KindWords words: KindWords {}
    // The row whose form is open.
    property var edited: null
    // Saving or deleting found it no longer in the list.
    property bool gone: false

    // Another kind chosen beside this page (a wide window): its form goes.
    Connections {
        target: entries
        function onKindChanged() { page.edited = null }
    }

    // Android's Back key: the form first; false: the list is what is shown.
    function back() {
        const was = edited !== null
        edited = null
        return was
    }
    function edit(row) {
        editor.kind = entries.kind
        editor.entryId = row.id
        editor.load(row.fields, row.at, row.note)
        gone = false
        edited = row
    }
    // Where it is from and what of it stays as it is.
    function origin(row) {
        if (row.timeStays)
            return row.ours ? qsTr("Source: %1. Its time stays; value and note can be changed.").arg(row.source)
                : qsTr("Source: %1. HealthLog keeps its value and time; the note can be changed.").arg(row.source)
        return row.ours ? qsTr("Source: %1").arg(row.source)
            : qsTr("Source: %1. HealthLog keeps its value; time and note can be changed.").arg(row.source)
    }
    function under(row) {
        return [row.at.toLocaleString(Qt.locale(), Locale.ShortFormat), row.source, row.waits ? qsTr("waits") : "", row.note]
            .filter(part => part.length > 0).join(" · ")
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: page.edited === null
        clip: true
        model: entries.rows
        // A new answer must not throw the reader back to the top.
        property real kept: 0
        onMovementEnded: kept = contentY
        onModelChanged: Qt.callLater(() => contentY = Math.min(kept, Math.max(0, contentHeight - height)))

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.smallSpacing

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: entries.rows.length > 0 ? Kirigami.MessageType.Warning : Kirigami.MessageType.Error
                visible: entries.error.length > 0
                text: entries.error
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: entries.deleted.length > 0
                text: qsTr("Deleted: %1").arg(page.words.value(entries.kind, entries.deleted))
                actions: Kirigami.Action {
                    text: qsTr("Undo")
                    onTriggered: entries.restore()
                }
            }
            KanteEmptyState {
                Layout.fillWidth: true
                visible: !entries.loading && entries.rows.length === 0 && entries.error.length === 0
                title: qsTr("No entries yet")
            }
        }
        delegate: KanteListRow {
            required property var modelData
            width: list.width
            text: page.words.value(entries.kind, modelData.text)
            subtitle: page.under(modelData)
            overflow: KanteListRow.Overflow.Wrap
            focusOnClick: false
            // Not in HealthLog yet: it is taken back on the Log page.
            enabled: modelData.id.length > 0
            onClicked: page.edit(modelData)
        }
        footer: ColumnLayout {
            width: list.width
            KanteLoader {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: entries.loading
            }
            KanteButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
                visible: entries.more && !entries.loading
                text: qsTr("Older entries")
                onClicked: entries.loadMore()
            }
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
                    text: qsTr("Change the entry")
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font: KanteStyle.smallFont
                color: KanteStyle.mutedTextColor
                text: page.edited ? page.origin(page.edited) : ""
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                visible: page.gone
                text: qsTr("This entry is no longer in the list. Nothing was changed; open it again.")
            }
            EntryForm {
                id: editor
                Layout.fillWidth: true
                valuesLocked: page.edited !== null && !page.edited.ours
                timeLocked: page.edited !== null && page.edited.timeStays
            }
            KanteButton {
                Layout.fillWidth: true
                text: qsTr("Save")
                emphasis: KanteButton.Emphasis.Primary
                enabled: editor.complete && editor.touched
                onClicked: {
                    // Not taken: the form stays, with what was typed.
                    page.gone = !entries.change(page.edited.id, editor.entered, editor.timeTouched ? editor.when() : page.edited.at, editor.note)
                    if (!page.gone) {
                        page.back()
                    }
                }
            }
            KanteButton {
                Layout.fillWidth: true
                text: qsTr("Delete")
                onClicked: {
                    page.gone = !entries.remove(page.edited.id)
                    if (!page.gone) {
                        page.back()
                    }
                }
            }
        }
    }
}
