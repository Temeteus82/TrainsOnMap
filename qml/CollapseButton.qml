import QtQuick

import TrainsOnMap

/// Disclosure caret for the left-column cards. Flip `collapsed` in onClicked.
///
/// The caret points down when collapsed (press to open) and up when expanded,
/// which is the accordion convention every desktop user already has.
IconButton {
    id: root

    property bool collapsed: false
    /// Names the thing being collapsed, for the assistive announcement.
    property string label: ""

    text: collapsed ? qsTr("Expand %1").arg(label) : qsTr("Collapse %1").arg(label)
    iconName: "chevron"
    iconRotation: collapsed ? 0 : 180
}
