import QtQuick
import QtQuick.Window

// The short accent pill at the left edge of the current entry in a
// navigation list, as WinUI's NavigationView draws it. Each row holds one
// with `current` bound to whether it is the current row; when the
// selection moves, the new row's pill sets out from where the old one was,
// its leading end first and the other catching up, so the selection travels
// instead of popping. Moved again on the way, it carries on from there at
// the speed it had. With reduced motion the pill simply moves.
//
// Place it where the pill rests (x, and centred down the row); `length` is
// its height there. Rows of one list find each other within their window
// by `group`; give a second list in the same window a group of its own.
Item {
    id: pill

    property bool current: false
    property string group
    property real length: 16
    property color color: Style.accent

    // The pill's ends in its own coordinates; at rest 0 and length.
    readonly property alias upper: top.value
    readonly property alias lower: foot.value
    property bool claimed: false

    implicitWidth: 3
    implicitHeight: length

    Spring { id: top; epsilon: 0.05 }
    Spring { id: foot; epsilon: 0.05; to: pill.length }

    function rest(): void {
        top.jump(0);
        foot.jump(length);
    }
    onLengthChanged: if (!top.running && !foot.running) rest()

    function hideNow(): void {
        claimed = true;
        fade.stop();
        bar.opacity = 0;
    }

    function fadeAway(): void {
        claimed = true;
        fade.stop();
        fade.to = 0;
        fade.start();
    }

    function appear(): void {
        fade.stop();
        fade.to = 1;
        fade.start();
    }

    onCurrentChanged: {
        if (current) {
            // The row the selection left may only hear of it after this
            // one, so the pill waits for it before setting out.
            claimed = false;
            rest();
            fade.stop();
            bar.opacity = 0;
            settle.restart();
        } else {
            settle.stop();
            claimed = false;
            SelectionTrail.leave(pill, Window.window, group, mapToItem(null, 0, upper).y, lower - upper, top.velocity, foot.velocity);
            depart.restart();
        }
    }

    Component.onCompleted: bar.opacity = current ? 1 : 0

    Timer {
        id: settle
        interval: 0
        onTriggered: {
            if (!pill.current) {
                return;
            }
            const from = SelectionTrail.claim(pill.Window.window, pill.group);
            let source = null;
            try {
                source = from && from.item ? from.item : null;
            } catch (e) {
                source = null;
            }
            if (!from || Style.reducedMotion) {
                if (source) {
                    source.hideNow();
                }
                pill.rest();
                if (from) {
                    bar.opacity = 1;
                } else {
                    pill.appear();
                }
                return;
            }
            const start = pill.mapFromItem(null, 0, from.sceneY).y;
            if (source) {
                source.hideNow();
            }
            const down = start < 0;
            top.motion = down ? Style.springPillTrail : Style.springPillLead;
            foot.motion = down ? Style.springPillLead : Style.springPillTrail;
            top.jump(start);
            foot.jump(start + from.length);
            bar.opacity = 1;
            top.to = 0;
            foot.to = pill.length;
            top.velocity = from.upperSpeed;
            foot.velocity = from.lowerSpeed;
        }
    }

    // The row it left: unless the next row's pill has taken over within a
    // moment, it fades.
    Timer {
        id: depart
        interval: 0
        onTriggered: {
            if (!pill.current && !pill.claimed) {
                pill.fadeAway();
            }
        }
    }

    NumberAnimation {
        id: fade
        target: bar
        property: "opacity"
        duration: Style.motionFast
        easing: Style.easeStandard
    }

    Rectangle {
        id: bar
        y: Math.min(pill.upper, pill.lower)
        width: pill.width
        height: Math.max(6, Math.abs(pill.lower - pill.upper))
        radius: Math.min(width, height) / 2
        color: pill.color
        visible: opacity > 0
    }
}
