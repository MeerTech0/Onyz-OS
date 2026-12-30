import QtQuick
import QtQuick.Templates as T
import WildOS.UI as UI

// The round button that takes the photo, and starts and stops a video: a
// ring with the accent in it for a photo, red for a video, and a red square
// while there is something to stop.
T.Button {
    id: control

    property bool video: false
    property bool stops: false
    property string tip

    implicitWidth: 60
    implicitHeight: 60
    padding: 0
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.4
    Accessible.name: tip
    Accessible.role: Accessible.Button

    background: Rectangle {
        radius: width / 2
        color: control.down ? UI.Style.surfacePressed : control.hovered && control.enabled ? UI.Style.surfaceSubtleHover : UI.Style.surfaceSubtleHoverClear
        border.width: 3
        border.color: UI.Style.iconInk

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: parent.radius
        }
    }

    contentItem: Item {
        Rectangle {
            property real side: control.stops ? 22 : control.down ? 40 : 44
            anchors.centerIn: parent
            width: side
            height: side
            radius: control.stops ? 5 : side / 2
            color: control.video || control.stops ? "#e5484d" : UI.Style.accent
            Behavior on side {
                NumberAnimation {
                    duration: UI.Style.motionFast
                    easing: UI.Style.easeOut
                }
            }
        }
    }

    UI.Tooltip {
        text: control.tip
        side: "above"
        visible: control.hovered && !control.down && control.tip.length > 0
    }
}
