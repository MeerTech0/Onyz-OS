import QtQml

// Where something that goes round for as long as the Store works has got to,
// 0 to 1. Every one of them moves on the same tick, 30 times a second: each
// move draws the whole window, and at the screen's own rate a small ring kept
// half a processor core busy for as long as an install took.
QtObject {
    id: beat

    property bool running: false
    property int duration: 1000
    readonly property real phase: running ? (Metrics.beat % duration) / duration : 0

    property bool counted: false
    function count(on: bool): void {
        if (on !== counted) {
            counted = on;
            Metrics.beating += on ? 1 : -1;
        }
    }

    onRunningChanged: count(running)
    Component.onCompleted: count(running)
    Component.onDestruction: count(false)
}
