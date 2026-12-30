import QtQuick

// When the PC restarts to finish updating, for the lock screen and over the
// screen saver, where the countdown on the desktop can't be seen (#638). It
// says that and nothing more, and is only there while a restart is on its
// way. Made only when Settings > Personalisation > Lock screen asks for it.
Item {
    id: countdown

    property real availableWidth: Infinity
    property int size: 15
    // Wanders slowly around its place, so nothing stays in one spot for
    // minutes. It moves with the seconds, which costs no frames of its own.
    property bool drifts: false
    property alias running: plan.running
    readonly property bool shown: plan.seconds >= 0

    // The last text stays while it fades away.
    property string line: ""

    function describe(seconds: int): string {
        if (seconds <= 0) {
            return qsTr("Restarting to finish updating");
        }
        const rest = seconds % 60;
        return qsTr("Restarting to finish updating in %1").arg(Math.floor(seconds / 60) + ":" + (rest < 10 ? "0" : "") + rest);
    }

    implicitWidth: pill.width
    implicitHeight: pill.height
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity {
        enabled: !countdown.drifts
        NumberAnimation { duration: Style.motionSlow; easing: Style.easeOut }
    }

    RestartPlan {
        id: plan
        onSecondsChanged: countdown.follow()
    }

    function follow(): void {
        if (plan.seconds >= 0) {
            line = describe(plan.seconds);
        }
    }
    Component.onCompleted: follow()

    Rectangle {
        id: pill

        // At most about a pixel a second each way.
        x: countdown.drifts && countdown.shown ? Math.round(40 * Math.sin(plan.seconds * 2 * Math.PI / 240)) : 0
        y: countdown.drifts && countdown.shown ? Math.round(24 * Math.sin(plan.seconds * 2 * Math.PI / 170)) : 0
        readonly property int padding: Math.round(countdown.size * 2.4)
        width: label.width + padding
        height: label.height + padding / 2
        radius: Math.min(height / 2, countdown.size * 1.35)
        color: Style.glassOnWallpaper
        border.width: 1
        border.color: Style.borderOnWallpaper

        Label {
            id: label
            anchors.centerIn: parent
            width: Math.min(Math.ceil(implicitWidth), Math.max(0, countdown.availableWidth - pill.padding))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: countdown.line
            size: countdown.size
            // Digits of one width, so the pill doesn't change size each second.
            font.features: { "tnum": 1 }
            color: Style.inkOnWallpaper
        }
    }
}
