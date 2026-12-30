import QtQuick
import QtQuick.Layouts

// The left side of a set-up sheet, the same in the installer and the first
// start: the mark and what is being done, then the steps. A step still to
// come has an empty dot, the one being done a filled dot, and one that is
// finished a tick. A step may have parts, `subs`, which show as names under
// it only while it is the current one. What goes at the foot of the list,
// such as links for help, is the default property.
//
// steps: [{ label, subs: [{ label, current }] }]
Item {
    id: list

    property string title
    property url logo
    property var steps: []
    property int current: 0
    // Every step is behind: the last one is ticked too.
    property bool finished: false
    default property alias foot: footColumn.data

    implicitWidth: 248
    implicitHeight: column.implicitHeight + 54

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 30
        anchors.bottomMargin: 24
        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.bottomMargin: 20
            spacing: 11

            Image {
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                source: list.logo
                sourceSize: Qt.size(60, 60)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }

            Label {
                Layout.fillWidth: true
                text: list.title
                size: 17
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Accessible.role: Accessible.List
            Accessible.name: list.title

            Repeater {
                model: list.steps.length

                ColumnLayout {
                    id: entry

                    required property int index
                    readonly property var step: list.steps[index] || ({ label: "" })
                    readonly property bool done: list.finished || index < list.current
                    readonly property bool active: !list.finished && index === list.current

                    Layout.fillWidth: true
                    spacing: 0

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.max(38, Math.ceil(label.implicitHeight) + 18)
                        radius: Style.radiusSm
                        color: entry.active ? Style.surfaceSelected : "transparent"
                        Accessible.role: Accessible.ListItem
                        //: Read out by a screen reader for a finished step of the set-up.
                        Accessible.name: entry.done ? qsTr("%1, done").arg(entry.step.label)
                            //: Read out by a screen reader for the step of the set-up being done now.
                            : entry.active ? qsTr("%1, current step").arg(entry.step.label) : entry.step.label

                        Item {
                            id: mark
                            x: list.LayoutMirroring.enabled ? parent.width - width - 10 : 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 16
                            height: 16

                            Rectangle {
                                visible: !entry.done
                                anchors.centerIn: parent
                                width: entry.active ? 9 : 7
                                height: width
                                radius: width / 2
                                color: entry.active ? Style.accent : "transparent"
                                border.width: entry.active ? 0 : 1.5
                                border.color: Style.inkMuted
                            }

                            Icon {
                                visible: entry.done
                                anchors.centerIn: parent
                                name: "checkmark"
                                size: 15
                                strokeWidth: 2.6
                                color: Style.accent
                            }
                        }

                        Label {
                            id: label
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 38
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: entry.step.label
                            size: 14
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                            font.weight: entry.active ? Style.weightMedium : Style.weightRegular
                            color: entry.active ? Style.ink : Style.inkMuted
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 38
                        Layout.topMargin: 3
                        Layout.bottomMargin: 5
                        visible: entry.active && (entry.step.subs || []).length > 1
                        spacing: 7

                        Repeater {
                            model: entry.active ? entry.step.subs || [] : []

                            Label {
                                required property var modelData
                                Layout.fillWidth: true
                                text: modelData.label
                                size: 13
                                wrapMode: Text.Wrap
                                elide: Text.ElideNone
                                color: modelData.current ? Style.ink : Style.inkMuted
                                Accessible.role: Accessible.ListItem
                                Accessible.name: modelData.current ? qsTr("%1, current step").arg(text) : text
                            }
                        }
                    }
                }
            }
        }

        Item {
            Layout.fillHeight: true
        }

        ColumnLayout {
            id: footColumn
            Layout.fillWidth: true
            Layout.leftMargin: 6
            spacing: 6
        }
    }
}
