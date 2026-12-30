import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

// The taskbar as the desktop draws it, at its real size: the bar or the
// floating panels, Start, task view, the pinned apps and the status area.
// The setup session has no desktop of its own, so Make it yours shows this
// one, small in its preview and full size behind the sheet. Its measurements
// are the taskbar's own (wildos-shell), and its colours follow the theme and
// the accent as they are picked.
Item {
    id: bar

    property bool leftAligned: false
    property bool floating: false
    // Off inside a masked picture, where an effect in an effect is not drawn.
    property bool shadows: true
    property string time
    property string date

    readonly property int barHeight: floating ? 62 : 52
    readonly property int side: floating ? 14 : 0
    readonly property string variant: UI.Style.dark ? "" : "-light"

    implicitHeight: floating ? 76 : 52
    Accessible.ignored: true

    // Docked: the whole width, with a hairline along the top.
    Rectangle {
        anchors.fill: parent
        visible: !bar.floating
        color: UI.Style.taskbarDocked

        Rectangle {
            width: parent.width
            height: 1
            color: UI.Style.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(46 / 255, 48 / 255, 52 / 255, 0.10)
        }
    }

    component Panel: Item {
        visible: bar.floating

        UI.BoxShadow {
            anchors.fill: parent
            visible: bar.shadows
            radius: 20
            surfaceColor: UI.Style.taskbarFloating
            borderWidth: UI.Style.dark ? 1 : 0
            borderColor: Qt.rgba(1, 1, 1, 0.12)
            color: UI.Style.taskbarShadow
            blur: 1.0
            blurMax: 40
            verticalOffset: 16
        }

        Rectangle {
            anchors.fill: parent
            visible: !bar.shadows
            radius: 20
            color: UI.Style.taskbarFloating
            border.width: UI.Style.dark ? 1 : 0
            border.color: Qt.rgba(1, 1, 1, 0.12)
        }
    }

    Panel {
        x: apps.x - 8
        width: apps.width + 16
        height: bar.barHeight
    }

    Panel {
        x: status.x - 16
        width: status.width + 32
        height: bar.barHeight
    }

    component Cell: Item {
        property alias icon: picture.name
        property alias fallback: picture.fallback
        property int size: 30

        width: 46
        height: bar.barHeight

        UI.ThemeIcon {
            id: picture
            anchors.centerIn: parent
            width: parent.size
            height: parent.size
        }
    }

    Row {
        id: apps
        x: bar.leftAligned ? bar.side + 8 : Math.round((bar.width - width) / 2)
        Behavior on x {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        Cell {
            icon: "wildos-start" + bar.variant
            fallback: "wildos-start"
        }

        Cell {
            icon: "wildos-task-view" + bar.variant
            fallback: "wildos-task-view"
        }

        Item {
            width: 13
            height: bar.barHeight

            Rectangle {
                anchors.centerIn: parent
                width: 1
                height: 28
                color: UI.Style.tone(0.16)
            }
        }

        Repeater {
            model: ["org.wildos.files", "brave-browser", "org.wildos.mail", "org.wildos.store", "org.wildos.settings"]

            Cell {
                required property string modelData
                icon: modelData
                fallback: "application-x-executable"
                width: 52
                size: 28
            }
        }
    }

    RowLayout {
        id: status
        anchors.right: parent.right
        anchors.rightMargin: bar.side + 16
        height: bar.barHeight
        spacing: 12

        UI.Glyph {
            implicitWidth: 16
            implicitHeight: 16
            path: "M12 3l7 3v6c0 4.4-3 7.6-7 9-4-1.4-7-4.6-7-9V6zM9 12l2 2 4-4"
            color: UI.Style.accentText
        }

        Rectangle {
            implicitWidth: 1
            implicitHeight: 24
            color: UI.Style.tone(0.16)
        }

        UI.Glyph {
            implicitWidth: 18
            implicitHeight: 18
            path: "M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.6 16a5 5 0 0 1 6.8 0"
            fillPath: "M13.5 19.5a1.5 1.5 0 1 1-3 0a1.5 1.5 0 1 1 3 0z"
            color: UI.Style.ink
        }

        UI.Glyph {
            implicitWidth: 18
            implicitHeight: 18
            path: "M4 9.5h4l5-4v13l-5-4H4zM16.5 9a4.5 4.5 0 0 1 0 6M19 6.5a8 8 0 0 1 0 11"
            color: UI.Style.ink
        }

        Column {
            UI.Label {
                anchors.right: parent.right
                text: bar.time
                size: 13
                font.weight: UI.Style.weightMedium
            }

            UI.Label {
                anchors.right: parent.right
                text: bar.date
                size: 12
                color: UI.Style.inkStatus
            }
        }
    }
}
