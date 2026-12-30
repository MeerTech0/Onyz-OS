import QtQuick
import WildOS.ScreenSavers

// The screen saver on one screen. KWin makes one of these for each monitor
// while the saver runs; each draws its own copy.
Item {
    id: screen

    required property QtObject effect

    anchors.fill: parent

    // It fades in from black over a second; it goes at once.
    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    Saver {
        id: saver
        anchors.fill: parent
        saver: screen.effect.previewSaver !== "" ? screen.effect.previewSaver : ScreenSaverSettings.saver
        running: screen.effect.screensOn
        // Pictures pan slowly and look smoother at the screen's own pace;
        // the drawn savers move fast enough that 30 frames is plenty. Half
        // of each on battery.
        fps: (saver.saver === "wallpapers" || saver.saver === "pictures" ? 60 : 30) / (screen.effect.onBattery ? 2 : 1)
        opacity: 0
        Component.onCompleted: opacity = 1
        Behavior on opacity {
            NumberAnimation { duration: 1000; easing.type: Easing.OutCubic }
        }
    }

    // At the top, as the savers with a clock have it at the bottom. Made
    // only when Settings > Personalisation > Lock screen asks for it.
    Loader {
        id: restart
        active: ScreenSaverSettings.restartCountdown && screen.effect.previewSaver === ""
        source: "RestartLine.qml"
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(screen.height * 0.08)
        onLoaded: {
            item.running = Qt.binding(() => screen.effect.screensOn);
            // Grows with the screen, as the savers' clock does.
            item.size = Qt.binding(() => Math.max(15, Math.round(screen.height * 0.018)));
            item.availableWidth = Qt.binding(() => screen.width - 160);
        }
    }
}
