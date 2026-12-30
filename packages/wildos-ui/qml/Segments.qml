import QtQuick
import QtQuick.Templates as T

// A few choices side by side in one outline, the chosen one filled with the
// accent: Yes and No, taskbar docked or floating (the installer and the
// first start). The fill slides to the new choice, its leading edge first,
// and follows a pointer that is pressed and moved along. Give it `model`
// as [{ value, text, enabled }] and bind `current`; picking one emits
// picked(value) and leaves `current` to its binding. In a ListRow it is named by the row's title.
//
// It is one stop for Tab, as a set of radio buttons is, and the arrow keys
// move the choice. Where the words need more room than there is, the
// choices go onto a second line.
T.Control {
    id: control

    property var model: []
    property var current
    property string accessibleName
    signal picked(var value)

    readonly property int chosen: {
        for (let i = 0; i < model.length; ++i) {
            if (model[i].value === current)
                return i;
        }
        return -1;
    }
    // The choice under a press, shown before it is let go.
    property int under: -1
    readonly property int at: under >= 0 ? under : chosen
    // Counts the choices as they are made. In a page loaded in the background
    // they come after the repeater has said how many there are, and nothing
    // would ask for them again.
    property int made: 0
    readonly property Item spot: made >= 0 && at >= 0 && at < repeater.count ? repeater.itemAt(at) : null
    property int restedAt: -1

    function follow(): void {
        if (!spot) {
            restedAt = -1;
            return;
        }
        const ends = [spot.x, spot.x + spot.width, spot.y];
        // The first time, and when only its size changed, it is just there.
        if (restedAt < 0 || (restedAt === at && !leftEnd.running && !rightEnd.running)) {
            leftEnd.jump(ends[0]);
            rightEnd.jump(ends[1]);
            line.jump(ends[2]);
        } else {
            if (restedAt !== at) {
                const right = ends[0] > leftEnd.value;
                leftEnd.motion = right ? Style.springTrail : Style.springLead;
                rightEnd.motion = right ? Style.springLead : Style.springTrail;
            }
            leftEnd.to = ends[0];
            rightEnd.to = ends[1];
            line.to = ends[2];
        }
        restedAt = at;
    }
    // Together, once everything that changed has changed.
    readonly property var watched: [at, spot, spot?.x, spot?.y, spot?.width]
    onWatchedChanged: follow()

    Spring { id: leftEnd; epsilon: 0.05 }
    Spring { id: rightEnd; epsilon: 0.05 }
    Spring { id: line; epsilon: 0.05; motion: Style.springLead }
    Spring {
        id: squeeze
        motion: to > 0 ? Style.springSqueeze : Style.springSqueezeAway
        to: control.under >= 0 && !Style.reducedMotion ? 1 : 0
    }

    readonly property real natural: {
        let total = 0;
        for (let i = 0; made >= 0 && i < repeater.count; ++i) {
            const item = repeater.itemAt(i);
            total += item ? item.implicitWidth : 0;
        }
        return Math.ceil(total);
    }

    padding: 3
    implicitWidth: natural + leftPadding + rightPadding
    implicitHeight: flow.implicitHeight + topPadding + bottomPadding
    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

    // The next choice that can be picked in that direction, going round.
    function step(from: int, by: int): void {
        const count = model.length;
        for (let i = 1; i <= count; ++i) {
            const at = (from + by * i + count * i) % count;
            if (model[at].enabled !== false) {
                picked(model[at].value);
                repeater.itemAt(at).forceActiveFocus(Qt.TabFocusReason);
                return;
            }
        }
    }

    background: Rectangle {
        radius: 10
        color: "transparent"
        border.width: 1
        border.color: Style.borderControl

        Rectangle {
            visible: control.spot !== null
            x: control.leftPadding + leftEnd.value + squeeze.value * 2
            y: control.topPadding + line.value + squeeze.value * 2
            width: Math.max(8, rightEnd.value - leftEnd.value - squeeze.value * 4)
            height: control.spot ? control.spot.height - squeeze.value * 4 : 0
            radius: 7
            opacity: control.spot && !control.spot.enabled ? 0.38 : 1
            color: Style.accent
        }
    }

    contentItem: Flow {
        id: flow

        function choiceAt(x: real, y: real): int {
            for (let i = 0; i < repeater.count; ++i) {
                const item = repeater.itemAt(i);
                if (item.enabled && x >= item.x && x < item.x + item.width && y >= item.y - 14 && y < item.y + item.height + 14) {
                    return i;
                }
            }
            return -1;
        }

        Repeater {
            id: repeater
            model: control.model.length
            onItemAdded: ++control.made
            onItemRemoved: ++control.made

            T.AbstractButton {
                id: segment

                required property int index
                readonly property var entry: control.model[index] || ({})
                readonly property bool selected: index === control.chosen
                readonly property bool filled: index === control.at
                readonly property bool lit: hovered && enabled && !filled

                PointerTrack {
                    keepMouse: true
                    onStarted: control.under = segment.index
                    onMoved: (dx, dy, x, y) => {
                        const p = segment.mapToItem(flow, x, y);
                        const over = flow.choiceAt(p.x, p.y);
                        if (dragging && over >= 0) {
                            control.under = over;
                        }
                    }
                    onEnded: (vx, vy, cancelled) => {
                        const over = control.under;
                        // Let go over itself is its own click.
                        if (!cancelled && dragging && over >= 0 && over !== segment.index) {
                            control.picked(control.model[over].value);
                        }
                        Qt.callLater(() => control.under = -1);
                    }
                }

                text: entry.text || ""
                enabled: entry.enabled !== false
                opacity: enabled ? 1 : 0.38
                implicitWidth: Math.ceil(label.implicitWidth) + 26
                implicitHeight: Math.max(30, Math.ceil(label.implicitHeight) + 12)
                width: Math.min(implicitWidth, control.availableWidth)
                padding: 0
                hoverEnabled: true
                focusPolicy: selected || control.chosen < 0 ? Qt.StrongFocus : Qt.ClickFocus
                Accessible.role: Accessible.RadioButton
                Accessible.name: text
                // "No" alone would not say what to.
                Accessible.description: control.accessibleName
                Accessible.checkable: true
                Accessible.checked: selected
                onClicked: control.picked(entry.value)
                Keys.onPressed: event => {
                    const mirrored = Qt.application.layoutDirection === Qt.RightToLeft;
                    if (event.key === Qt.Key_Up || event.key === (mirrored ? Qt.Key_Right : Qt.Key_Left)) {
                        control.step(index, -1);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Down || event.key === (mirrored ? Qt.Key_Left : Qt.Key_Right)) {
                        control.step(index, 1);
                        event.accepted = true;
                    }
                }

                background: Rectangle {
                    radius: 7
                    Behavior on color {
                        ColorAnimation { duration: Style.hoverDuration }
                    }
                    color: segment.filled ? Style.surfaceHoverClear : segment.lit ? Style.surfaceHover : Style.surfaceHoverClear

                    FocusRing {
                        visible: segment.visualFocus
                        targetRadius: parent.radius
                    }
                }

                contentItem: Label {
                    id: label
                    text: segment.text
                    size: 14
                    horizontalAlignment: Text.AlignHCenter
                    font.weight: segment.filled ? Style.weightMedium : Style.weightRegular
                    color: segment.filled ? Style.textOnAccent : segment.lit ? Style.ink : Style.inkStatus
                    Behavior on color {
                        ColorAnimation { duration: Style.motionFast }
                    }
                }
            }
        }
    }
}
