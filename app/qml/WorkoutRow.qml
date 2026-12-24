import QtQuick
import Kante
import "Metrics.js" as Metrics

// A training in a list: its sport, when it was and its main figures.
KanteListRow {
    required property var modelData
    text: Metrics.sport(modelData.sport)
    subtitle: modelData.when + "\n" + modelData.about
    overflow: KanteListRow.Overflow.Wrap
    focusOnClick: false
}
