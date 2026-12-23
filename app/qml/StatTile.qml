import QtQuick
import org.kde.kirigami as Kirigami
import Kante

// A figure in a KanteBento. It opens nothing, so it is no button.
KanteCard {
    id: tile
    property string key
    property alias label: figure.label
    property string value
    property alias trend: figure.trend
    property alias good: figure.good

    // The look of a KanteBentoTile.
    borderColor: KanteStyle.frameColor
    chamfer: KanteStyle.chamferSmall
    implicitHeight: figure.implicitHeight + 2 * figure.anchors.margins

    KanteKpi {
        id: figure
        value: tile.value.length > 0 ? tile.value : "–"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: Kirigami.Units.largeSpacing
    }
}
