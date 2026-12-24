import QtQuick
import QtQuick.Controls as QQC2
import "."

/**
 * A KanteTextField with a popup, the frame shared by KanteDateField, KanteTimeField and
 * KanteSearchCombo: the text field, a button inside its right end with room for it in the text,
 * the button and Escape closing `popup`, and where a popup goes (`placeOf`). Not for apps.
 *
 *   ┌─────────────────────[▾]┐  mark: drawn in the button
 *   └────────────────────────┘
 *   ┌──────────┐                popup: below, or above without room
 */
KanteTextField {
    id: field

    property QQC2.Popup popup: null
    property alias mark: button.data

    /** Down was pressed. */
    signal openByKey()
    /** The button was pressed while the popup was closed. */
    signal openByButton()
    /** Escape closed the popup. */
    signal dismissed()

    /**
     * `popup`'s place in the field's coordinates, inside the window (see KanteStyle.popupPlace);
     * closed, its place below, which needs no walk up to the window.
     */
    function placeOf(popup, above) {
        if (!popup.visible) {
            return { x: 0, y: height + KanteStyle.unit(2), above: false }
        }
        return KanteStyle.popupPlace(field, popup.width, popup.implicitHeight, above)
    }

    rightPadding: button.width + KanteStyle.unit(6)

    Keys.onDownPressed: openByKey()
    // The field keeps the focus, so the popup never sees Escape itself.
    Keys.onEscapePressed: function (event) {
        event.accepted = popup.visible
        if (!popup.visible) {
            return
        }
        popup.close()
        dismissed()
    }

    KanteToolButton {
        id: button
        anchors.right: parent.right
        anchors.rightMargin: KanteStyle.unit(2)
        anchors.verticalCenter: parent.verticalCenter
        height: Math.max(KanteStyle.unit(20), field.height - KanteStyle.unit(4))
        width: height
        padding: 0
        display: QQC2.AbstractButton.IconOnly
        focusPolicy: Qt.NoFocus
        Accessible.name: field.placeholderText
        onClicked: field.popup.visible ? field.popup.close() : field.openByButton()
    }
}
