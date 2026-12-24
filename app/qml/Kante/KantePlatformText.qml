import QtQuick
import QtQuick.Controls.impl
import "."

/**
 * Keeps what the app's style draws of a control's text from being read as markup: the style
 * guesses the format, so a picture in the text would be loaded, and in a button it crashes the
 * app (Qt 6.12).
 *
 *   KantePlatformText { owner: button }
 *   KantePlatformText { owner: field }     guards the placeholder; what is typed is plain anyway
 *
 * A button's label (IconLabel) has no format to set: once `text` holds a "<", the label gets it
 * made harmless. Any other label gets the plain format.
 *
 * A contentItem of the app's own keeps its text and a format it names. One that shows `text`
 * when it is built and leaves the format to a guess counts as the style's; two empty
 * texts are the same.
 * Not covered:
 *   - A style that builds its label only after the text is set (Basic, Fusion and Material do not).
 *   - A button whose contentItem the app exchanges at run time for an IconLabel showing `text`,
 *     and whose text gets its first "<" after that: the new label has it before the guard.
 */
QtObject {
    id: guard

    required property Item owner
    property string text: owner.placeholderText !== undefined ? owner.placeholderText : owner.text

    readonly property Item _content: owner.contentItem ?? null
    // The style's own label of a button: told by its text, before the guard changes that.
    property IconLabel _iconLabel: null
    // The label of a switch or check box: a bare Text in some styles, plain from the first "<" on.
    property Text _textLabel: null
    // Stays set: the label follows the guard from then on.
    property bool _marked: false

    // Restores nothing: a label the app exchanges would get the markup back.
    readonly property Binding _harmless: Binding {
        target: guard._iconLabel
        property: "text"
        value: KanteStyle.platformText(guard.text)
        when: guard._iconLabel !== null && guard._marked
        restoreMode: Binding.RestoreNone
    }

    Component.onCompleted: {
        _find()
        _mark()
    }
    on_ContentChanged: {
        _find()
        _mark()
    }
    onTextChanged: _mark()

    function _mark() {
        _marked = _marked || KanteStyle.platformText(text) !== text
        if (_marked && _textLabel !== null && _textLabel.textFormat === Text.AutoText) {
            _textLabel.textFormat = Text.PlainText
        }
    }

    function _find() {
        if (_content !== null && _content === _iconLabel) {
            return
        }
        const button = _content instanceof IconLabel
        _iconLabel = button && _content.text === text ? _content : null
        _textLabel = _content instanceof Text && _content.text === text ? _content : null
        if (!button) {
            _makePlain(owner)
        }
    }

    // CheckLabel and PlaceholderText are the styles' own; others are told by the text they show.
    function _makePlain(item) {
        const styles = item instanceof CheckLabel || item instanceof PlaceholderText
        const shows = item instanceof Text && text !== "" && item.text === text
        if ((styles || shows) && item.textFormat === Text.AutoText) {
            item.textFormat = Text.PlainText
        }
        for (const child of item.children) {
            _makePlain(child)
        }
    }
}
