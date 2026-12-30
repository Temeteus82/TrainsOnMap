import QtQuick
import QtQuick.Controls.Basic

import TrainsOnMap

/// Icon-only button (close, refresh, collapse). `text` is never drawn: it names
/// the button for assistive tech and in the tooltip.
AbstractButton {
    id: root

    property string iconName: ""
    property real iconRotation: 0

    implicitWidth: 32
    implicitHeight: 32
    // Reachable by Tab, but a click doesn't pull focus off the map or a list.
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.5

    // The control handles Space itself; Enter is this app's convention on top.
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    // Declared, not the attached `ToolTip.text` form: that one loads its tip from
    // the QtQuick.Controls module, which isn't deployed (the app imports Basic).
    ToolTip {
        visible: root.hovered || root.visualFocus
        delay: 600
        text: root.text
    }

    background: Rectangle {
        radius: 8
        color: root.down ? Theme.subtlePress : (root.hovered ? Theme.subtleHover : "transparent")
        border.color: Theme.focusRing
        // Not visualFocus: that drops when the window is reactivated, while the
        // button still has focus. Clicks never focus it, so this is keyboard-only.
        border.width: root.activeFocus ? 2 : 0
    }
    contentItem: Item {
        AppIcon {
            anchors.centerIn: parent
            name: root.iconName
            color: Theme.textMuted
            size: TypeScale.iconMd
            rotation: root.iconRotation
            Behavior on rotation {
                enabled: !Theme.reducedMotion
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }
        }
    }
}
