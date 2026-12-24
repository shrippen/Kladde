import QtQuick

/**
 * The text of every component: shown as it is. Qt guesses the format otherwise, and a title or a
 * file name with "<img src=…>" in it would load that address. Not for apps.
 */
Text {
    textFormat: Text.PlainText
}
