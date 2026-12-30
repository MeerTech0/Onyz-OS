import QtQuick
import QtQuick.Templates as T
import WildOS.UI as UI

// The volume bar beside the speaker (AppVideos.dc): 80 by 4, a white fill
// on a faint track, with a knob only under the pointer.
T.Slider {
    id: control

    implicitWidth: 80
    implicitHeight: 18
    padding: 0
    from: 0
    to: 100
    stepSize: 1
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    wheelEnabled: true
    Accessible.name: qsTr("Volume")

    // Held, the track grows and the knob with it, and pulled past an end the
    // track stretches and springs back, as the shared Slider does.
    UI.Spring {
        id: thick
        motion: control.pressed ? UI.Style.springTrack : UI.Style.springTrackRest
        epsilon: 0.02
        to: control.pressed && !UI.Style.reducedMotion ? 8 : 4
    }
    UI.Spring {
        id: past
        motion: UI.Style.springSnapBack
        epsilon: 0.05
    }
    UI.Spring {
        id: grip
        motion: control.pressed ? UI.Style.springHandle : control.hovered ? UI.Style.springKnob : UI.Style.springHandleRest
        to: UI.Style.reducedMotion ? 1 : control.pressed ? 1.3 : control.hovered ? 1.1 : 1
    }
    UI.PointerTrack {
        id: finger
        onMoved: (dx, dy, x) => {
            const along = x - control.leftPadding;
            const over = along > control.availableWidth ? along - control.availableWidth : Math.min(0, along);
            if (dragging && (over !== 0 || past.held) && !UI.Style.reducedMotion) {
                past.drag(UI.Style.stretch(over, 24));
            }
        }
        onEnded: past.letGo()
    }

    background: Item {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: thick.value * (1 - Math.abs(past.value) / 260)
        transform: Scale {
            origin.x: past.value > 0 ? 0 : control.availableWidth
            xScale: 1 + Math.abs(past.value) / Math.max(1, control.availableWidth) * 0.7
        }

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: VideosStyle.overPictureTrack
        }
        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            radius: height / 2
            color: "#ffffff"
            opacity: Player.muted ? 0.4 : 1
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * control.availableWidth + past.value * 0.7 - width / 2
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 12
        height: 12
        radius: 6
        color: "#ffffff"
        scale: grip.value
        visible: control.hovered || control.pressed || control.visualFocus

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: 6
        }
    }
}
