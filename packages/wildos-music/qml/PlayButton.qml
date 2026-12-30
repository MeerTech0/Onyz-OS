import QtQuick
import QtQuick.Templates as T
import WildOS.Music
import WildOS.UI as UI

// The big round play and pause button (AppMusic.dc): a 40px white disc
// with a near black glyph in either scheme.
T.Button {
    id: control

    property real side: 40

    implicitWidth: side
    implicitHeight: side
    padding: 0
    transform: UI.Press { pressed: control.pressed }
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.5
    Accessible.name: Player.playing ? qsTr("Pause") : qsTr("Play")
    Accessible.role: Accessible.Button
    onClicked: Player.playPause()

    background: Rectangle {
        radius: width / 2
        color: MusicStyle.playDisc
        border.width: UI.Style.dark ? 0 : 1
        border.color: UI.Style.borderSubtle
        scale: lift.value
        UI.Spring {
            id: lift
            motion: UI.Style.springKnob
            to: control.hovered && !UI.Style.reducedMotion ? 1.05 : 1
        }

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: parent.radius
        }
    }

    contentItem: Item {
        MusicIcon {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: Player.playing ? 0 : 1
            name: Player.playing ? "pause" : "play"
            size: control.side * 0.45
            strokeWidth: 2.4
            color: MusicStyle.playGlyph
        }
    }

    UI.Tooltip {
        text: control.Accessible.name
        visible: control.hovered && !control.down
    }
}
