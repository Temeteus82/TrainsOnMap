pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import TrainsOnMap

/// Departure/arrival board for a clicked station. Bound to a StationBoardService.
Card {
    id: root

    required property StationBoardService service

    // U2-O4: a panel fading in on the right is a silent event for a screen-reader
    // user, and Qt Quick has no live-region equivalent to announce it. Focus
    // already enters this root when the panel opens (U2-W4), so naming the root
    // and giving it a role turns that focus move into the announcement — the
    // practical Qt-native form of the same thing.
    Accessible.role: Accessible.Pane
    Accessible.name: root.service.hasSelection
                     ? qsTr("Departure board for %1").arg(root.service.stationName)
                     : qsTr("Station board")
    Accessible.description: qsTr("Press Escape to close.")

    // U2-W4: Escape closes the board, same as the detail panel.
    Shortcut {
        sequences: [StandardKey.Cancel]
        enabled: root.service.hasSelection
        onActivated: root.service.clear()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.padding
        spacing: 8

        // ---- Header ------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    Layout.fillWidth: true
                    text: root.service.stationName
                    font.bold: true
                    font.pointSize: TypeScale.title
                    color: Theme.textStrong
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("Station board")
                    color: Theme.textMuted
                    font.pointSize: TypeScale.caption
                }
            }
            IconButton {
                iconName: "close"
                text: qsTr("Close")
                onClicked: root.service.clear()
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.service.status
            color: Theme.textMuted
            font.pointSize: TypeScale.caption
            visible: text.length > 0
        }

        BusyIndicator {
            running: root.service.loading
            visible: running
            Layout.alignment: Qt.AlignHCenter
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.hairline }

        // ---- Board -------------------------------------------------------
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.service.board
            spacing: 0
            ScrollBar.vertical: ThinScrollBar { id: vbar }

            delegate: Item {
                id: boardRow
                required property string trainLabel
                required property string destination
                required property string timeText
                required property string estimateText
                required property string track
                required property int delayMinutes
                required property bool cancelled
                required property bool arriving
                required property string causeText
                width: ListView.view.width
                height: rowLayout.implicitHeight + 12

                RowLayout {
                    id: rowLayout
                    anchors.fill: parent
                    anchors.leftMargin: 2
                    anchors.rightMargin: 12 + (vbar.visible ? vbar.width : 0)
                    spacing: 10

                    // Time (scheduled + live estimate)
                    ColumnLayout {
                        spacing: 0
                        // Floor, not a fixed width: a 12-hour locale renders
                        // "9:12 AM", which a hard 50 px clipped (U2-W6).
                        Layout.minimumWidth: 50
                        Label {
                            textFormat: Text.PlainText
                            text: boardRow.timeText
                            font.pointSize: TypeScale.body
                            font.bold: true
                            font.strikeout: boardRow.cancelled
                            color: Theme.textStrong
                        }
                        Label {
                            textFormat: Text.PlainText
                            text: boardRow.estimateText
                            visible: text.length > 0
                            font.pointSize: TypeScale.caption
                            color: boardRow.delayMinutes > 0 ? Theme.delayLate : Theme.delayEarly
                        }
                    }

                    // Train label + destination
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: boardRow.trainLabel + (boardRow.arriving ? qsTr("  · arrives") : "")
                            font.pointSize: TypeScale.body
                            font.bold: true
                            color: Theme.textStrong
                            elide: Text.ElideRight
                        }
                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: boardRow.destination
                            font.pointSize: TypeScale.caption
                            color: Theme.textMuted
                            elide: Text.ElideRight
                        }
                        // Delay cause (top-level category, e.g. "Onnettomuus"), when known.
                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: boardRow.causeText
                            color: Theme.textMuted
                            font.pointSize: TypeScale.caption
                            font.italic: true
                            // A detailed reason ("Liikenteenohjaus: Yhteyden odotus") does
                            // not fit this column on one line, and the longest ones need
                            // more than two, so wrap without a line cap and let the row grow.
                            wrapMode: Text.Wrap
                            visible: text.length > 0
                        }
                    }

                    // Track + delay
                    ColumnLayout {
                        spacing: 0
                        Layout.alignment: Qt.AlignRight
                        Label {
                            textFormat: Text.PlainText
                            Layout.alignment: Qt.AlignRight
                            text: boardRow.track.length > 0 ? qsTr("Trk %1").arg(boardRow.track) : ""
                            visible: text.length > 0
                            font.pointSize: TypeScale.caption
                            color: Theme.textMuted
                        }
                        Label {
                            textFormat: Text.PlainText
                            Layout.alignment: Qt.AlignRight
                            text: boardRow.cancelled
                                  ? qsTr("Cancelled")
                                  : (boardRow.delayMinutes === 0
                                     ? "±0"
                                     : (boardRow.delayMinutes > 0 ? "+" : "") + boardRow.delayMinutes)
                            font.pointSize: TypeScale.caption
                            font.bold: true
                            color: boardRow.cancelled || boardRow.delayMinutes > 0
                                   ? Theme.delayLate
                                   : (boardRow.delayMinutes < 0 ? Theme.delayEarly : Theme.textMuted)
                        }
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: Theme.hairline
                    opacity: 0.5
                }
            }
        }
    }
}
