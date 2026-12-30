import QtQuick
import QtQuick.Effects

import TrainsOnMap

/// The surface every floating panel sits on: one radius, border, padding and
/// soft shadow, so the cards read as one family over the map.
Rectangle {
    id: root

    /// Inset for the card's content. Consumers apply it (`anchors.margins`), as
    /// some of them also derive their own height from it.
    readonly property int padding: 16

    radius: 12
    color: Theme.cardBg
    border.color: Theme.hairline
    border.width: 1

    RectangularShadow {
        z: -1   // behind the card's own fill
        anchors.fill: parent
        radius: root.radius
        blur: 20
        offset: Qt.vector2d(0, 4)
        color: Theme.shadow
    }
}
