import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import TrainsOnMap

/// A single labelled switch row, keyboard-focusable with a visible focus ring
/// (same accessibility pattern as InfoPanel's Appearance segments). Used for every
/// on/off setting in the panels.
Item {
    id: root

    property bool checked: false
    property string label: ""

    signal toggled()

    Layout.fillWidth: true
    // 32 px: a step toward the 44 px desktop hit-target guideline without
    // ballooning the sidebar (5 of these stack per screen). The row grows past it
    // when the label wraps — a translated "Long-distance" or the OS "Large text"
    // setting used to clip against a fixed height (U2-W6).
    implicitHeight: Math.max(32, labelText.implicitHeight + 10)

    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: label
    Accessible.checkable: true
    Accessible.checked: checked

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.toggled()
            event.accepted = true
        }
    }

    // Hover fill and keyboard focus ring; reaches past the row so the label stays
    // aligned with the text around it.
    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: -6
        anchors.rightMargin: -6
        radius: 8
        color: hover.hovered ? Theme.subtleHover : "transparent"
        border.color: Theme.focusRing
        border.width: root.activeFocus ? 2 : 0
    }

    RowLayout {
        anchors.fill: parent
        spacing: 8

        Label {
            id: labelText
            Layout.fillWidth: true
            text: root.label
            font.pointSize: TypeScale.body
            color: Theme.textStrong
            // Wrap rather than elide: these name what the switch does, and half
            // a label with an ellipsis is worse than two lines.
            wrapMode: Text.Wrap
        }

        // On/off is carried by the thumb's side and the fill, not by hue alone.
        Rectangle {
            Layout.preferredWidth: 34
            Layout.preferredHeight: 20
            radius: height / 2
            color: root.checked ? Theme.accent : "transparent"
            border.color: root.checked ? Theme.accent : Theme.controlOutline
            border.width: 1.5

            Rectangle {
                width: 12
                height: 12
                radius: 6
                x: root.checked ? parent.width - width - 4 : 4
                anchors.verticalCenter: parent.verticalCenter
                color: root.checked ? Theme.accentText : Theme.controlOutline
                Behavior on x {
                    enabled: !Theme.reducedMotion
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }
            }
        }
    }

    HoverHandler { id: hover }
    TapHandler { onTapped: root.toggled() }
}
