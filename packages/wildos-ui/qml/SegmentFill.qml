import QtQuick

// The fill behind the chosen part of a strip of choices. It moves as the
// accent one in Segments does: to the choice under a press at once, its
// leading end first, giving a little until the press is let go. Place it
// before the row, in the same parent, so that it lies behind the words.
Rectangle {
    id: fill

    // The row's Repeater and which of its parts is chosen, or, for parts
    // that are written out, `chosen` itself.
    property Repeater parts: null
    property int index: -1
    property Item chosen: made >= 0 && parts && index >= 0 && index < parts.count ? parts.itemAt(index) : null
    // The part being pressed.
    property Item under: null
    readonly property Item spot: under || chosen
    property Item rested: null

    // On a page made in the background the Repeater has its count long
    // before its parts, and nothing else tells when they are there.
    property int made: 0
    Component.onCompleted: ++made
    Connections {
        target: fill.parts
        function onItemAdded() {
            ++fill.made;
        }
        function onItemRemoved() {
            ++fill.made;
        }
    }

    function follow(): void {
        if (!spot) {
            rested = null;
            return;
        }
        const start = spot.x;
        const end = spot.x + spot.width;
        // Moved by the row being laid out, not by a new choice.
        if (!rested || (rested === spot && !leftEnd.running && !rightEnd.running)) {
            leftEnd.jump(start);
            rightEnd.jump(end);
            line.jump(spot.y);
        } else {
            if (rested !== spot) {
                const right = start > leftEnd.value;
                leftEnd.motion = right ? Style.springTrail : Style.springLead;
                rightEnd.motion = right ? Style.springLead : Style.springTrail;
            }
            leftEnd.to = start;
            rightEnd.to = end;
            line.to = spot.y;
        }
        rested = spot;
    }
    // Together, once everything that changed has changed.
    readonly property var watched: [spot, spot?.x, spot?.y, spot?.width]
    onWatchedChanged: follow()

    Spring { id: leftEnd; epsilon: 0.05 }
    Spring { id: rightEnd; epsilon: 0.05 }
    Spring { id: line; epsilon: 0.05; motion: Style.springLead }
    Spring {
        id: squeeze
        motion: to > 0 ? Style.springSqueeze : Style.springSqueezeAway
        to: fill.under && !Style.reducedMotion ? 1 : 0
    }

    visible: spot !== null
    x: (spot?.parent?.x ?? 0) + leftEnd.value + squeeze.value * 2
    y: (spot?.parent?.y ?? 0) + line.value + squeeze.value * 2
    width: Math.max(8, rightEnd.value - leftEnd.value - squeeze.value * 4)
    height: (spot?.height ?? 0) - squeeze.value * 4
}
