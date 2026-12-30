import QtQuick
import QtQuick.Templates as T
import WildOS.UI as UI

// The player bar's seek and volume bars (AppMusic.dc): a 4px track with a
// fill in the scheme's ink and, for seeking, a 12px knob of the same. The bar follows `source`
// except while it is being dragged; `committed` reports where it was let go.
T.Slider {
    id: control

    property real source: 0
    property bool knob: true
    property color fill: MusicStyle.barFill
    property string accessibleName
    // Shows the time under the pointer in a small label above the bar.
    property bool timeTip: false

    signal committed(real value)

    implicitHeight: 16
    implicitWidth: 420
    padding: 0
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    wheelEnabled: false
    Accessible.name: accessibleName
    Accessible.role: Accessible.Slider

    Binding on value {
        value: control.source
        when: !control.pressed
        restoreMode: Binding.RestoreNone
    }
    onPressedChanged: {
        if (!pressed) {
            committed(value);
        }
    }
    Keys.onLeftPressed: committed(Math.max(from, value - (to - from) / 20))
    Keys.onRightPressed: committed(Math.min(to, value + (to - from) / 20))

    HoverHandler {
        id: pointer
    }

    Rectangle {
        id: tip
        readonly property real at: control.pressed ? control.visualPosition * control.availableWidth
                                                   : Math.max(0, Math.min(control.availableWidth, pointer.point.position.x))
        visible: control.timeTip && control.enabled && (pointer.hovered || control.pressed)
        x: Math.round(Math.max(0, Math.min(control.width - width, at - width / 2)))
        y: -height - 8
        z: 1
        width: tipLabel.implicitWidth + 16
        height: tipLabel.implicitHeight + 8
        radius: UI.Style.radiusXs
        color: UI.Style.glassMenu
        border.width: 1
        border.color: UI.Style.borderMenu

        UI.Label {
            id: tipLabel
            anchors.centerIn: parent
            size: 12
            text: MusicStyle.time(control.pressed ? control.value : control.from + tip.at / Math.max(1, control.availableWidth) * (control.to - control.from))
        }
    }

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
            color: MusicStyle.barTrack
        }
        Rectangle {
            width: Math.max(0, Math.min(parent.width, control.visualPosition * parent.width))
            height: parent.height
            radius: height / 2
            color: control.enabled ? control.fill : MusicStyle.barTrack
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * control.availableWidth + past.value * 0.7 - width / 2
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 12
        height: 12
        radius: 6
        visible: control.enabled && (control.knob || control.hovered || control.pressed || control.visualFocus)
        color: MusicStyle.barFill
        scale: grip.value

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: 6
        }
    }
}
