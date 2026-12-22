pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import "."

/**
 * The panel under a `KanteBento` whose tiles are being picked (`KanteBento.picking`).
 *
 *   ┌───────────────────────────────┐   ┌───────────────────────────────┐
 *   │ Steps                    Hide │   │ Tap a tile, then its new …    │
 *   │ [ Small ][ Wide ][ Big ]      │   │ HIDDEN  [+ Pulse] [+ Mood]    │
 *   └───────────────────────────────┘   └───────────────────────────────┘
 *     a tile is picked                    none is picked
 *
 *   bento        the KanteBento it belongs to
 *   hiddenKeys   the tiles offered to show again; default: every tile with `shown: false`. Name
 *                them where the app hides some for reasons of its own.
 * The app owns sizes and what is shown: the signals ask, the app stores and sets the tiles'
 * `columnSpan`, `rowSpan` and `shown`.
 */
Rectangle {
    id: panel

    property KanteBento bento: null
    property var hiddenKeys: _tiles.filter(t => t.shown === false).map(t => t.key)
    property string tipText: qsTr("Tap a tile, then its new place. Or hold and drag it.")
    property string hideText: qsTr("Hide")
    property string hiddenText: qsTr("Hidden")
    /** The words for KanteBento.Size, in its order. */
    property list<string> sizeTexts: [qsTr("Small"), qsTr("Wide"), qsTr("Big")]
    /** `size` is one of KanteBento.Size. */
    signal sizeAsked(string key, int size)
    signal hideAsked(string key)
    signal showAsked(string key)

    readonly property var _tiles: bento?._tiles ?? []
    readonly property string _key: bento?.pickedKey ?? ""

    function _nameOf(key) {
        return _tiles.find(t => t.key === key)?.text ?? key
    }

    implicitWidth: KanteStyle.unit(360)
    implicitHeight: content.implicitHeight + 2 * content.anchors.margins
    color: KanteStyle.sunkenColor

    Rectangle {
        width: parent.width
        height: 1
        color: KanteStyle.ruleColor
    }

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: KanteStyle.unit(12)
        spacing: KanteStyle.unit(8)

        RowLayout {
            Layout.fillWidth: true
            visible: panel._key !== ""

            QQC2.Label {
                objectName: "panelName"
                Layout.fillWidth: true
                text: panel._nameOf(panel._key)
                color: KanteStyle.strongTextColor
                font.bold: true
                elide: Text.ElideRight
            }
            KanteButton {
                objectName: "panelHide"
                text: panel.hideText
                onClicked: panel.hideAsked(panel._key)
            }
        }
        KanteSegmented {
            id: sizes
            objectName: "panelSizes"
            Layout.fillWidth: true
            visible: panel._key !== ""
            model: panel.sizeTexts
            onActivated: index => {
                panel.sizeAsked(panel._key, index)
                // What the tile has, should the app say no.
                currentIndex = panel.bento.sizeOf(panel._key)
            }
        }
        // Not on the property itself: KanteSegmented writes it when tapped, which ends a binding.
        Binding {
            target: sizes
            property: "currentIndex"
            value: panel.bento?.sizeOf(panel._key) ?? KanteBento.Size.Small
        }

        QQC2.Label {
            Layout.fillWidth: true
            visible: panel._key === ""
            text: panel.tipText
            color: KanteStyle.mutedTextColor
            wrapMode: Text.Wrap
        }
        KanteSectionLabel {
            visible: hidden.visible
            text: panel.hiddenText
        }
        Flow {
            id: hidden
            Layout.fillWidth: true
            visible: panel._key === "" && panel.hiddenKeys.length > 0
            spacing: KanteStyle.unit(6)

            Repeater {
                model: panel.hiddenKeys

                KanteButton {
                    required property string modelData
                    text: "+ " + panel._nameOf(modelData)
                    onClicked: panel.showAsked(modelData)
                }
            }
        }
    }
}
