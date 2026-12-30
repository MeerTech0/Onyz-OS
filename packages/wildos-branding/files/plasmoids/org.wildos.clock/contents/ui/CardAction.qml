import QtQuick
import WildOS.UI as UI

// The design's notification buttons: 32 px tall, 8 px corners, 12 px text.
// Primary is the accent fill; secondary a light fill with a hairline edge.
// The hit area reaches 44 px tall so it stays easy to tap. The two ends of a
// phone call are green and red with a handset, as on a phone.
CardButton {
    id: action

    property string text
    property bool primary: false
    // "answer" or "end" on a call's buttons.
    property string call
    readonly property bool filled: primary || call !== ""
    readonly property color callColor: call !== "answer" ? UI.Style.danger : UI.Style.dark ? "#7fd8a4" : UI.Style.success
    readonly property color textColor: call !== "" ? (UI.Style.dark ? "#0f1530" : "#ffffff") : primary ? UI.Style.textOnAccent : UI.Style.ink
    readonly property real implicitTextWidth: label.implicitWidth
    readonly property real iconRoom: call !== "" ? 20 : 0
    // The words with 10 px either side.
    readonly property real neededWidth: Math.ceil(implicitTextWidth) + iconRoom + 20

    implicitHeight: 44
    fillHeight: 32
    baseColor: call !== "" ? callColor : primary ? UI.Style.accent : UI.Style.surfaceControl
    hoverColor: call !== "" ? Qt.lighter(callColor, 1.08) : primary ? UI.Style.accentHover : UI.Style.surfaceHover
    // A filled button darkens while held rather than turning grey.
    pressedColor: call !== "" ? Qt.darker(callColor, 1.15) : primary ? UI.Style.accentPressed : UI.Style.surfacePressed
    accessibleName: text

    Rectangle {
        visible: !action.filled
        anchors.centerIn: parent
        width: action.width
        height: 32
        radius: 8
        color: "transparent"
        border.width: 1
        border.color: UI.Style.borderControl
    }

    Row {
        anchors.centerIn: parent
        spacing: 6

        UI.Glyph {
            anchors.verticalCenter: parent.verticalCenter
            visible: action.call !== ""
            width: 14
            height: 14
            rotation: action.call === "end" ? 135 : 0
            path: "M21 16.4v2.9a2 2 0 0 1-2.2 2A18.6 18.6 0 0 1 2.7 5.2a2 2 0 0 1 2-2.2h2.9a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1l-1.2 1.2a15 15 0 0 0 5.6 5.6l1.2-1.2a2 2 0 0 1 2.1-.5c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z"
            color: action.textColor
        }

        UI.Label {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, action.width - 16 - action.iconRoom)
            horizontalAlignment: Text.AlignHCenter
            text: action.text
            size: 12
            font.weight: action.filled ? UI.Style.weightSemiBold : UI.Style.weightMedium
            color: action.textColor
        }
    }
}
