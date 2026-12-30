import QtQuick

// Drawn 2px outside its target, like the design's outline-offset.
Rectangle {
    property real targetRadius: Style.spaced ? Style.highlightRadius : Style.buttonRadius
    // Floating, round the highlight, whose corners it shares.
    readonly property int sides: Style.spaced ? Style.vertical ? Style.insetAcross : Style.insetAlong : 0
    readonly property int ends: Style.spaced ? Style.vertical ? Style.insetAlong : Style.insetAcross : 0

    anchors.fill: parent
    anchors.leftMargin: sides - 4
    anchors.rightMargin: sides - 4
    anchors.topMargin: ends - 4
    anchors.bottomMargin: ends - 4
    radius: targetRadius + 4
    color: "transparent"
    border.width: 2
    border.color: Style.accent
    z: 10
}
