import QtQuick
import org.kde.kirigami as Kirigami
import "."

/**
 * Kante look for a menu or other popup: place inside it. Draws a nearly
 * opaque cut-corner card behind the content, hides the platform background
 * (it stays, so the popup keeps the platform's size) and hands the Kante
 * colors to the content (menu items). Nothing in Kante Light and System.
 * On a stepped card a popup with little padding gets more above and below, so a full-width row
 * (a combo's or menu's first and last) stays out of the notches.
 */
Item {
    id: skin

    required property var popup

    visible: false

    KanteScope { target: skin.popup ? skin.popup.contentItem : null }

    /** Widest visible item of a menu (0 for other popups); re-read whenever it opens. */
    readonly property real widestItem: {
        var p = skin.popup
        if (!p || typeof p.itemAt !== "function" || !p.visible) {
            return 0
        }
        var w = 0
        for (var i = 0; i < p.count; i++) {
            var item = p.itemAt(i)
            if (item && item.visible) {
                w = Math.max(w, item.implicitWidth)
            }
        }
        return w
    }

    // The padding the stair asks for; 0 leaves the popup's own.
    property real topRoom: 0
    property real bottomRoom: 0

    // Read with the popup's own padding back in place, so no binding reads what it writes.
    function fit() {
        topRoom = 0
        bottomRoom = 0
        const p = skin.popup
        if (!p || !KanteStyle.themed || !KanteOutline.stepped(KanteStyle.chamferSmall, 0)) {
            return
        }

        // Rows one step in from the sides only need to clear one step, others the whole stair.
        const s = KanteStyle.cornerStep
        const need = Math.min(p.leftPadding, p.rightPadding) >= s ? s : 2 * s
        topRoom = p.topPadding < need ? need : 0
        bottomRoom = p.bottomPadding < need ? need : 0
    }

    Component.onCompleted: fit()
    Connections {
        target: skin.popup
        function onAboutToShow() { skin.fit() }
    }
    Connections {
        target: KanteStyle
        function onCornersChanged() { skin.fit() }
        function onThemedChanged() { skin.fit() }
    }
    Binding {
        target: skin.popup
        property: "topPadding"
        value: skin.topRoom
        when: skin.topRoom > 0
        restoreMode: Binding.RestoreBindingOrValue
    }
    Binding {
        target: skin.popup
        property: "bottomPadding"
        value: skin.bottomRoom
        when: skin.bottomRoom > 0
        restoreMode: Binding.RestoreBindingOrValue
    }
    // A menu sizes itself, and a height once written to it would stay.
    readonly property bool comboList: !!popup && !!popup.parent && popup.parent.popup === popup
    // Some styles size a combo's list from its rows alone: add the room, or the last row is cut.
    Binding {
        target: skin.popup
        property: "height"
        value: {
            const p = skin.popup
            const list = p ? p.contentItem : null
            const win = list ? list.Window.window : null
            if (!win) {
                return 0
            }
            return Math.min(list.implicitHeight + p.topPadding + p.bottomPadding,
                            win.height - Math.max(0, p.topMargin) - Math.max(0, p.bottomMargin))
        }
        when: skin.comboList && (skin.topRoom > 0 || skin.bottomRoom > 0)
              && skin.popup.contentItem !== null && skin.popup.contentItem.Window.window !== null
        restoreMode: Binding.RestoreBindingOrValue
    }

    // Not a replacement of `background`: Qt hides a background it replaces,
    // so the platform one put back on leaving Kante stayed hidden and
    // unsized (a see-through menu in Kante Light, which starts from Kante).
    // A popup without a background still gets the card, behind its content.
    readonly property Item kanteCard: KanteCard {
        parent: !KanteStyle.themed || !skin.popup ? null
              : skin.popup.background ? skin.popup.background.parent
              : skin.popup.contentItem ? skin.popup.contentItem.parent : null
        visible: parent !== null
        anchors.fill: parent
        z: -0.5
        color: KanteStyle.dialogColor
        borderColor: KanteStyle.frameColor
        barColor: KanteStyle.focusColor
        barHeight: KanteStyle.unit(3)
        chamfer: KanteStyle.chamferSmall
    }

    // Styles like Material and Basic size a menu from its background: at
    // least the widest item, so its label is not cut.
    Binding {
        target: skin.popup ? skin.popup.background : null
        property: "implicitWidth"
        value: Math.max(Kirigami.Units.gridUnit * 11,
                        skin.widestItem + (skin.popup ? skin.popup.leftPadding + skin.popup.rightPadding : 0))
        when: KanteStyle.themed
        restoreMode: Binding.RestoreBindingOrValue
    }

    Binding {
        target: skin.popup ? skin.popup.background : null
        property: "opacity"
        value: 0
        when: KanteStyle.themed
        restoreMode: Binding.RestoreBindingOrValue
    }
}
