import QtQuick
import WildOS.Mail
import WildOS.UI as UI

// What a message swiped aside uncovers: the Archive picture on the accent,
// which grows once letting go would archive it.
Item {
    id: backing

    // How far the row has gone, and which way.
    property real uncovered: 0
    property int way: -1
    property bool armed: uncovered > 110

    Rectangle {
        x: backing.way < 0 ? parent.width - width - 6 : 6
        width: Math.max(0, Math.min(parent.width - 12, backing.uncovered - 6))
        height: parent.height - 1
        radius: UI.Style.radiusXs
        color: backing.armed ? UI.Style.accent : UI.Style.surfaceSelected
        clip: true
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }

        MailIcon {
            x: backing.way < 0 ? parent.width - width - 24 : 24
            anchors.verticalCenter: parent.verticalCenter
            name: "archive"
            size: 20
            color: backing.armed ? UI.Style.textOnAccent : UI.Style.iconMuted
            scale: UI.Style.reducedMotion ? 1 : grow.value
            UI.Spring {
                id: grow
                motion: UI.Style.springArmed
                to: backing.armed ? 1.2 : 0.7
            }
        }
    }
}
