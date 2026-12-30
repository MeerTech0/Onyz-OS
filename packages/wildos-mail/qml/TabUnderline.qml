import QtQuick
import WildOS.UI as UI

// The accent line under the open tab of a ribbon, or of Focused and Other.
// It slides to the tab picked, its leading end first, as the fill of the
// shared Segments does. Place it beside the row that holds the tabs.
Rectangle {
    id: line

    property Item tab: null
    // Where the row of tabs starts, in the line's own parent.
    property real rowX: 0

    visible: tab !== null
    x: leftEnd.value
    width: Math.max(0, rightEnd.value - leftEnd.value)
    radius: height / 2
    color: UI.Style.accent

    property Item restedAt: null

    function follow(): void {
        if (!tab) {
            restedAt = null;
            return;
        }
        const from = rowX + tab.x;
        const to = from + tab.width;
        // The first time, and when only the tab's place or size changed, it
        // is just there.
        if (!restedAt || (restedAt === tab && !leftEnd.running && !rightEnd.running)) {
            leftEnd.jump(from);
            rightEnd.jump(to);
        } else {
            if (restedAt !== tab) {
                const forwards = from > leftEnd.value;
                leftEnd.motion = forwards ? UI.Style.springTrail : UI.Style.springLead;
                rightEnd.motion = forwards ? UI.Style.springLead : UI.Style.springTrail;
            }
            leftEnd.to = from;
            rightEnd.to = to;
        }
        restedAt = tab;
    }
    // Together, once everything that changed has changed.
    readonly property var watched: [tab, tab?.x, tab?.width, rowX]
    onWatchedChanged: follow()

    UI.Spring { id: leftEnd; epsilon: 0.05 }
    UI.Spring { id: rightEnd; epsilon: 0.05 }
}
