import QtQuick
import QtQuick.Controls.Basic

import TrainsOnMap

/// Thin muted-ink scrollbar, readable on the card in both themes; the stock
/// handle is painted from the system palette and clashes with it.
ScrollBar {
    id: root

    contentItem: Rectangle {
        implicitWidth: 5
        visible: root.size < 1   // nothing to scroll, nothing to show
        radius: width / 2
        color: Theme.textMuted
        opacity: root.pressed ? 0.75 : (root.hovered ? 0.55 : 0.35)
        // U2-O5: gated like every other animation in the app.
        Behavior on opacity {
            enabled: !Theme.reducedMotion
            NumberAnimation { duration: 120 }
        }
    }
}
