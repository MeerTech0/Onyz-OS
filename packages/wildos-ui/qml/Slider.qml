import QtQuick
import QtQuick.Templates as T

// The design's range input, as in the quick settings flyout (Flyouts.dc):
// a 4px track, as WinUI draws it, filled with the accent up to a 16px
// accent thumb that grows a little under the pointer. While held the track
// thickens to 8px and the value shows above the thumb; pulled past an end
// the track stretches and springs back. From wildos-settings WSlider, which the
// flyout's LevelSlider copies; Page Up and Down move by ten as on Windows.
//
// The mouse wheel leaves the value alone, so scrolling a page never drags a
// slider that passes under the pointer. A slider in a flyout that does not
// scroll (volume, brightness) sets `wheelEnabled: true`.
T.Slider {
    id: control

    property string accessibleName
    // Set while the value is shown muted (sound off), so the fill reads as
    // inactive.
    property bool dimmed: false
    // The flyout look from EmptyStates.dc: a 4px track (tone 0.16, radius
    // 2) filled with the accent, and a 16px white knob.
    property bool flat: false
    // What shows above the thumb while it is held: the value, or how far
    // along it is where the value would mean nothing (a speed from -1 to
    // 1). Words the slider gives a screen reader are used here too; "" shows
    // nothing.
    property string valueText: Accessible.description.length > 0 ? Accessible.description
        : stepSize >= 1 && from >= 0 ? Math.round(value).toLocaleString(Qt.locale(), "f", 0)
        : Math.round((value - from) / Math.max(1e-9, to - from) * 100).toLocaleString(Qt.locale(), "f", 0)
    property bool previewHover: false
    property bool previewFocus: false

    readonly property bool lit: (hovered || previewHover) && enabled

    implicitHeight: 36
    implicitWidth: 240
    from: 0
    to: 100
    stepSize: 1
    wheelEnabled: false
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    opacity: enabled ? 1 : Style.disabledOpacity
    Accessible.name: accessibleName

    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            const step = (to - from) / 10;
            finger.write("value", Math.max(from, Math.min(to, value + (event.key === Qt.Key_PageUp ? step : -step))));
            moved();
            event.accepted = true;
        }
    }

    readonly property real run: availableWidth - 16
    // Goes straight to where the pointer is once it has caught up with it.
    property bool caught: false

    Spring {
        id: at
        motion: Style.springStep
        to: control.visualPosition
    }
    Spring {
        id: thick
        motion: control.pressed ? Style.springTrack : Style.springTrackRest
        epsilon: 0.02
        to: control.pressed && !Style.reducedMotion ? 8 : 4
    }
    // Pixels past the end, already eased.
    Spring {
        id: past
        motion: Style.springSnapBack
        epsilon: 0.05
    }
    Spring {
        id: grip
        motion: control.pressed ? Style.springHandle : control.lit ? Style.springKnob : Style.springHandleRest
        to: Style.reducedMotion ? 1 : control.pressed ? 1.3 : control.lit ? 1.1 : 1
    }
    Spring {
        id: shown
        motion: control.pressed ? Style.springBubble : Style.springBubbleAway
        to: control.pressed ? 1 : 0
    }

    onVisualPositionChanged: {
        if (caught && finger.active) {
            at.jump(visualPosition);
        }
    }

    PointerTrack {
        id: finger
        // As the slider itself works out where a pointer is, so the two never
        // disagree.
        function place(x: real): real {
            const along = (x - control.leftPadding - 8) / Math.max(1, control.run);
            const share = Style.clamp01(control.mirrored ? 1 - along : along);
            const value = control.valueAt(share);
            if (value !== control.value) {
                write("value", value);
                control.moved();
            }
            return along;
        }
        onStarted: (x, y) => {
            control.caught = false;
            at.motion = Style.springJump;
            if (Math.abs(x - control.leftPadding - 8 - at.value * control.run) >= 12) {
                place(x);
            }
        }
        onMoved: (dx, dy, x) => {
            if (!dragging) {
                return;
            }
            if (!at.running) {
                control.caught = true;
            } else if (!control.caught) {
                at.motion = Style.springFollow;
            }
            const along = place(x);
            const over = along > 1 ? along - 1 : along < 0 ? along : 0;
            if ((over !== 0 || past.held) && !Style.reducedMotion) {
                past.drag(Style.stretch(over * control.run, 24));
            }
        }
        onEnded: {
            control.caught = false;
            at.motion = Style.springStep;
            past.letGo();
        }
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
            color: control.flat ? Style.borderControl : Style.surfaceTrack
        }

        Rectangle {
            x: control.mirrored ? parent.width - width : 0
            width: Style.clamp01(control.mirrored ? 1 - at.value : at.value) * parent.width
            height: parent.height
            radius: height / 2
            color: control.dimmed ? Style.inkSubtle : Style.accent
        }
    }

    handle: Rectangle {
        id: thumb
        x: control.leftPadding + at.value * control.run + past.value * 0.7
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 16
        height: 16
        radius: 8
        color: control.flat ? Style.sliderKnob : control.dimmed ? Style.inkSubtle : Style.accent
        border.width: control.flat && !Style.dark ? 1 : 0
        border.color: Style.borderControl
        scale: grip.value

        FocusRing {
            visible: control.visualFocus || control.previewFocus
            targetRadius: 8
        }
    }

    Loader {
        active: shown.value > 0 && control.valueText.length > 0
        z: 1
        x: control.leftPadding + 8 + at.value * control.run - width / 2
        y: control.topPadding + control.availableHeight / 2 - 16 - height
        opacity: Style.clamp01(shown.value)
        scale: Style.reducedMotion ? 1 : 0.5 + 0.5 * shown.value
        // Upright while it slides; it leans only when pulled past an end.
        rotation: past.value * 0.63
        transformOrigin: Item.Bottom
        sourceComponent: Rectangle {
            implicitWidth: Math.max(34, Math.ceil(figure.implicitWidth) + 18)
            implicitHeight: 26
            radius: Style.radiusSm
            color: Style.glassMenu
            border.width: 1
            border.color: Style.borderMenu

            Label {
                id: figure
                anchors.centerIn: parent
                text: control.valueText
                size: 13
            }
        }
    }
}
