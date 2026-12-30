import QtQuick

// What lights up behind a taskbar button, centred in its parent. On the
// floating bar it is as tall and as round as TaskbarStyle says every
// highlight is, or the whole pill when the button is the only one in it;
// a docked bar draws it at the size each button gives. Along means along
// the bar and across means its thickness, so both are right on a rail.
Rectangle {
    property real along
    property real dockedAlong: along
    property real dockedAcross
    property real dockedRadius
    // The panel says so when the button has a pill to itself.
    property bool alone: false

    readonly property bool spaced: TaskbarStyle.spaced
    readonly property bool upright: TaskbarStyle.vertical
    readonly property bool whole: spaced && alone
    // How far it reaches past its usual size on every side.
    readonly property int reach: whole ? TaskbarStyle.pillGap : 0
    readonly property real length: spaced ? along + 2 * reach : dockedAlong
    readonly property real thickness: spaced ? TaskbarStyle.highlightHeight + 2 * reach : dockedAcross

    anchors.centerIn: parent
    width: upright ? thickness : length
    height: upright ? length : thickness
    radius: !spaced ? dockedRadius : whole ? TaskbarStyle.pillRadius
        : Math.min(TaskbarStyle.highlightRadius, width / 2, height / 2)
}
