import QtQuick
import QtQuick.Templates as T

// The design's switch, squared as on Onyz OS Mobile: 42 by 24 with 7px
// corners, outlined with an ink block when off, accent filled with an
// on-accent block when on. The 15px block grows a little under the pointer,
// stretches while held and while it is moving fast, and can be dragged or
// flicked across; the colour follows it.
// From wildos-settings Toggle and wildos-welcome Toggle, whose `locked`
// state is kept: a locked switch stays hoverable so
// `lockedReason` can say why it cannot change, which a disabled control
// could not. Text, if set, sits to the left like the "On" / "Off" label in
// Windows Settings rows; it may give an access key ("&Wi-Fi", see Button).
//
// A switch with no text, or whose text is only "On" or "Off", says what it
// turns on through `accessibleName`; on the right of a ListRow it takes the
// row's title by itself.
//
// Bind `checked` to the backend and write it back in onToggled; the binding
// survives the click.
T.Switch {
    id: control

    property string accessibleName
    property bool locked: false
    property string lockedReason
    property bool previewHover: false
    property bool previewFocus: false
    property bool accessKeys: true

    readonly property bool lit: (hovered || previewHover) && enabled && !locked

    implicitWidth: (text.length > 0 ? label.implicitWidth + spacing : 0) + 42
    implicitHeight: 24
    spacing: 12
    padding: 0
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    checkable: !locked
    opacity: enabled && !locked ? 1 : Style.disabledOpacity
    Accessible.name: accessibleName.length > 0 ? accessibleName : label.plainText
    Accessible.description: locked ? lockedReason : ""

    // Qt Quick's buttons take Alt and the key marked in their text, but on
    // a check box, radio button or switch they only report a click, so the
    // control changes here, as it does on Windows. A click from the pointer
    // or Space comes after a press and is left alone.
    property bool pressedFirst: false
    onPressed: pressedFirst = true
    onCanceled: pressedFirst = false
    onClicked: {
        if (!pressedFirst && checkable && accessKeys && text.indexOf("&") >= 0 && AccessKeys.index(text) >= 0) {
            forceActiveFocus(Qt.ShortcutFocusReason);
            toggle();
            toggled();
        }
        pressedFirst = false;
    }

    // The block, from 0 at the left to 1 at the right. Pulled past either
    // end it gives by a few pixels.
    readonly property real reach: 21
    Spring {
        id: slide
        motion: Style.springSwitch
        to: control.checked !== control.mirrored ? 1 : 0
    }
    Spring {
        id: size
        motion: Style.springKnob
        epsilon: 0.02
        to: control.down || control.lit ? 17 : 15
    }
    Spring {
        id: hold
        motion: Style.springKnobStretch
        epsilon: 0.02
        to: control.down ? (Style.reducedMotion ? 3 : 5) : 0
    }
    PointerTrack {
        id: finger
        property real from: 0
        enabled: control.checkable
        onStarted: from = slide.value
        onMoved: dx => {
            if (!dragging) {
                return;
            }
            const at = from + dx / control.reach;
            slide.drag(at < 0 ? Style.stretch(at * control.reach, 8) / control.reach
                : at > 1 ? 1 + Style.stretch((at - 1) * control.reach, 8) / control.reach : at);
        }
        onEnded: (vx, vy, cancelled) => {
            if (!slide.held) {
                return;
            }
            // Where it would have come to rest decides, so a flick counts.
            // The switch itself reads its position when it is let go.
            if (!cancelled) {
                const right = slide.value + vx / control.reach * 0.12 > 0.5;
                control.position = right !== control.mirrored ? 1 : 0;
            }
            slide.letGo();
            slide.velocity = Math.max(-14, Math.min(14, slide.velocity));
        }
    }

    indicator: Rectangle {
        id: track
        readonly property real on: Style.clamp01(control.mirrored ? 1 - slide.value : slide.value)
        x: control.width - width
        anchors.verticalCenter: parent.verticalCenter
        width: 42
        height: 24
        radius: Style.radiusToggle
        // Fades both ways in Fluent's 83ms.
        Behavior on color {
            ColorAnimation { duration: Style.hoverDuration }
        }
        color: control.down ? Style.surfaceControlPressed : control.lit ? Style.surfaceHover : Style.surfaceHoverClear
        border.width: 1.5
        border.color: Qt.alpha(Style.toggleOffBorder, Style.toggleOffBorder.a * (1 - on))

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            opacity: track.on
            Behavior on color {
                ColorAnimation { duration: Style.hoverDuration }
            }
            color: control.down ? Style.accentPressed : control.lit ? Style.accentHover : Style.accent
        }

        Rectangle {
            id: knob
            readonly property real inset: (track.height - height) / 2
            width: size.value + hold.value + (slide.held || slide.running ? Math.min(5, Math.abs(slide.velocity) * 0.35) : 0)
            height: size.value
            radius: 4
            y: inset
            x: inset + slide.value * (track.width - width - 2 * inset)
            color: Style.toggleOffKnob

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                opacity: track.on
                color: Style.accentDot
            }
        }

        FocusRing {
            visible: control.visualFocus || control.previewFocus
            targetRadius: track.radius
        }
    }

    contentItem: AccessLabel {
        id: label
        visible: control.text.length > 0
        source: control.text
        keys: control.accessKeys
        rightPadding: 54
        horizontalAlignment: Text.AlignRight
    }

    LazyTooltip {
        text: control.lockedReason
        shown: control.locked && control.hovered && control.lockedReason.length > 0
    }
}
