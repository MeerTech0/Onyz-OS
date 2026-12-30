import QtQuick
import QtQuick.Layouts
import QtMultimedia
import WildOS.Camera
import WildOS.UI as UI

// Onyz OS Camera: the live picture, and under it photo or video, the
// shutter, the timer, the mirror, the camera and the last shot. The space
// around the picture is dark in both schemes, as in Videos.
UI.AppWindow {
    id: window

    property bool videoMode: false
    property bool closing: false
    // A video is being made or written, which keeps its Feed alive.
    property bool finishing: false
    // Seconds left on the timer, or 0 when it is not running.
    property int countdown: 0
    property int attempt: 0
    // Kept here, as the Feed that made it may be gone.
    property url still

    readonly property var cameras: devices.videoInputs
    readonly property bool off: CameraApp.switchedOff || CameraApp.protectedOff
    property var device: null
    readonly property var feed: feedLoader.item
    readonly property bool live: feed !== null && feed.live && !feed.failed
    readonly property bool recording: feed !== null && feed.recording
    // Off while the window is put away, unless a video is being made.
    readonly property bool wanted: device !== null && !off && visible && visibility !== Window.Minimized
    readonly property string problem: CameraApp.protectedOff ? "protected" : CameraApp.switchedOff ? "off" : device === null ? "none"
        : feed !== null && feed.failed ? "failed" : ""

    width: 960
    height: 672
    minimumWidth: 640
    minimumHeight: 460
    title: qsTr("Camera")

    function chooseDevice() {
        const next = cameras.length > 0 ? CameraApp.pick(cameras, devices.defaultVideoInput) : null;
        if (next === null || device === null || String(next.id) !== String(device.id) || next.description !== device.description) {
            device = next;
            restart();
        }
    }
    function restart() {
        cancelTimer();
        attempt += 1;
    }
    function delayText(seconds) {
        return seconds === 3 ? qsTr("3 seconds") : seconds === 10 ? qsTr("10 seconds") : qsTr("No timer");
    }
    function openMenu(button, entries) {
        menu.entries = entries;
        // The menu's own height is only known once it has been open.
        menu.popup(button, 0, -entries.length * UI.Style.menuItemHeight - menu.topPadding - menu.bottomPadding - 6);
    }
    function say(message) {
        toast.show(message);
    }

    // The shutter: takes the shot, or stops the video or the timer.
    function shutter() {
        if (countdown > 0) {
            cancelTimer();
        } else if (recording) {
            feed.stopVideo();
        } else if (live && !feed.busy) {
            if (CameraApp.delay > 0) {
                countdown = CameraApp.delay;
                tick.restart();
            } else {
                take();
            }
        }
    }
    function cancelTimer() {
        tick.stop();
        countdown = 0;
    }
    function take() {
        if (!live || feed.busy) {
            return;
        }
        const path = videoMode ? CameraApp.nextVideo() : CameraApp.nextPhoto();
        if (path.length === 0) {
            say(videoMode ? qsTr("Videos can't be written to, so nothing was recorded.") : qsTr("Pictures can't be written to, so the photo wasn't taken."));
        } else if (videoMode) {
            if (CameraApp.microphoneOff) {
                say(qsTr("The microphone is off, so this video has no sound."));
            }
            finishing = true;
            feed.startVideo(path);
        } else {
            feed.takePhoto(path);
            flash.restart();
        }
    }
    function leaveIfClosing() {
        if (closing) {
            Qt.quit();
        }
    }

    onOffChanged: {
        cancelTimer();
        if (recording) {
            feed.stopVideo();
        }
    }
    onRecordingChanged: CameraApp.recording = recording
    onClosing: close => {
        cancelTimer();
        // A shot on its way to the disk is finished first, out of sight.
        if (feed !== null && feed.busy) {
            close.accepted = false;
            closing = true;
            window.hide();
            if (feed.recording) {
                feed.stopVideo();
            }
        }
    }
    onCamerasChanged: {
        // An unplugged camera sends nothing more: what was recorded is kept.
        if (recording && !cameras.some(c => String(c.id) === String(device.id))) {
            feed.stopVideo();
        }
        chooseDevice();
    }
    Component.onCompleted: chooseDevice()

    // A button reached with Tab keeps Space and Enter for itself.
    Shortcut {
        sequences: ["Space", "Return", "Enter"]
        autoRepeat: false
        enabled: !menu.visible && !(window.activeFocusItem?.visualFocus ?? false)
        onActivated: window.shutter()
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.countdown > 0
        onActivated: window.cancelTimer()
    }

    MediaDevices {
        id: devices
    }
    Timer {
        id: tick
        interval: 1000
        repeat: true
        onTriggered: {
            window.countdown -= 1;
            if (window.countdown <= 0) {
                window.cancelTimer();
                window.take();
            }
        }
    }
    Connections {
        target: window.feed
        function onPhotoDone(path) {
            if (!CameraApp.keep(path)) {
                window.say(qsTr("The photo couldn't be saved."));
            }
            window.leaveIfClosing();
        }
        function onVideoDone(path) {
            window.still = window.feed.still;
            Qt.callLater(() => window.finishing = false);
            if (!CameraApp.keep(path)) {
                window.say(qsTr("The video couldn't be saved."));
            }
            window.leaveIfClosing();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: window.maximised ? 0 : 1
        spacing: 0

        UI.TitleBar {
            Layout.fillWidth: true
            tall: true
            frame: window.frame
            showTitle: false

            Row {
                anchors.left: parent.left
                anchors.leftMargin: -2
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 20
                    source: "qrc:/qt/qml/WildOS/Camera/data/wildos-camera.svg"
                    sourceSize.width: 40
                    sourceSize.height: 40
                }
                UI.Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Camera")
                    font.weight: UI.Style.weightMedium
                    color: window.active ? UI.Style.ink : UI.Style.inkMuted
                }
            }
        }

        Rectangle {
            id: stage
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#0c0d10"
            clip: true

            Loader {
                id: feedLoader
                anchors.fill: parent
                // A new attempt or another camera needs a new Feed; the video
                // being made is finished before the old one goes.
                property int made: 0
                active: window.finishing || (window.wanted && made === window.attempt)
                visible: window.live
                sourceComponent: Feed {
                    device: window.device
                }
                onActiveChanged: Qt.callLater(catchUp)
                function catchUp() {
                    if (!active) {
                        made = window.attempt;
                    }
                }
                Connections {
                    target: window
                    function onAttemptChanged() {
                        Qt.callLater(feedLoader.catchUp);
                    }
                }
            }

            Rectangle {
                anchors.fill: parent
                color: "#ffffff"
                opacity: 0
                SequentialAnimation on opacity {
                    id: flash
                    running: false
                    NumberAnimation { to: UI.Style.reducedMotion ? 0 : 0.7; duration: 0 }
                    NumberAnimation { to: 0; duration: UI.Style.motionSlow }
                }
            }

            UI.Spinner {
                anchors.centerIn: parent
                large: true
                visible: window.problem.length === 0 && !window.live
                color: "#ffffff"
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(420, parent.width - 48)
                visible: window.problem.length > 0
                spacing: 8

                UI.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.bottomMargin: 6
                    name: "camera"
                    size: 40
                    strokeWidth: 1.5
                    color: Qt.rgba(1, 1, 1, 0.6)
                }
                UI.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    size: 18
                    font.weight: UI.Style.weightSemiBold
                    color: "#ffffff"
                    text: window.problem === "protected" || window.problem === "off" ? qsTr("The camera is off")
                        : window.problem === "none" ? qsTr("No camera found") : qsTr("The camera isn't sending a picture")
                }
                UI.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: Qt.rgba(1, 1, 1, 0.8)
                    text: window.problem === "protected" ? qsTr("Maximum protection keeps it off for every app.")
                        : window.problem === "off" ? qsTr("It's switched off for every app.")
                        : window.problem === "none" ? qsTr("Plug one in, or check the camera switch or cover on your laptop.")
                        : qsTr("Another app may be using it. Close that app, then try again.")
                }
                UI.Button {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 10
                    kind: "primary"
                    visible: window.problem !== "none"
                    text: window.problem === "protected" ? qsTr("Open Settings") : window.problem === "off" ? qsTr("Turn it on") : qsTr("Try again")
                    onClicked: {
                        if (window.problem === "protected") {
                            CameraApp.openProtection();
                        } else if (window.problem === "off") {
                            CameraApp.switchOn();
                        } else {
                            window.restart();
                        }
                    }
                }
            }

            Rectangle {
                anchors.top: parent.top
                anchors.topMargin: 16
                anchors.horizontalCenter: parent.horizontalCenter
                visible: window.recording
                width: clock.width + 24
                height: 30
                radius: 15
                color: Qt.rgba(0, 0, 0, 0.6)

                Row {
                    id: clock
                    anchors.centerIn: parent
                    spacing: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8
                        height: 8
                        radius: 4
                        color: "#ff5a5f"
                    }
                    UI.Label {
                        anchors.verticalCenter: parent.verticalCenter
                        size: 13
                        color: "#ffffff"
                        font.features: ({ "tnum": 1 })
                        text: {
                            const s = window.recording ? window.feed.seconds : 0;
                            return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: window.countdown > 0
                text: window.countdown
                font.family: UI.Style.fontFamily
                font.pixelSize: Math.min(160, stage.height * 0.4)
                font.weight: UI.Style.weightSemiBold
                color: "#ffffff"
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.45)
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 88

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                enabled: !window.recording && window.countdown === 0

                UI.SegmentButton {
                    text: qsTr("Photo")
                    checked: !window.videoMode
                    onClicked: window.videoMode = false
                }
                UI.SegmentButton {
                    text: qsTr("Video")
                    checked: window.videoMode
                    onClicked: window.videoMode = true
                }
            }

            Shutter {
                anchors.centerIn: parent
                video: window.videoMode
                stops: window.recording || window.countdown > 0
                enabled: window.live
                tip: window.countdown > 0 ? qsTr("Cancel the timer") : window.recording ? qsTr("Stop recording")
                    : window.videoMode ? qsTr("Record a video") : qsTr("Take a photo")
                onClicked: window.shutter()
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                UI.IconButton {
                    id: cameraButton
                    anchors.verticalCenter: parent.verticalCenter
                    compact: true
                    visible: window.cameras.length > 1
                    enabled: !window.recording
                    iconName: "camera"
                    tip: qsTr("Choose a camera")
                    onClicked: {
                        window.openMenu(cameraButton, window.cameras.map(c => ({
                            text: c.description,
                            checked: window.device !== null && String(c.id) === String(window.device.id),
                            run: () => {
                                CameraApp.choose(c);
                                window.chooseDevice();
                            }
                        })));
                    }
                }
                UI.IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    compact: true
                    glyph: "M8 7v10H2zM16 7v10h6z"
                    dashedGlyph: "M12 4v16"
                    iconColor: CameraApp.mirror ? UI.Style.accentText : UI.Style.iconInk
                    Accessible.checkable: true
                    Accessible.checked: CameraApp.mirror
                    tip: CameraApp.mirror ? qsTr("Stop mirroring the view") : qsTr("Mirror the view")
                    onClicked: CameraApp.mirror = !CameraApp.mirror
                }
                UI.IconButton {
                    id: timerButton
                    anchors.verticalCenter: parent.verticalCenter
                    compact: true
                    enabled: !window.recording && window.countdown === 0
                    iconName: "clock"
                    iconColor: CameraApp.delay > 0 ? UI.Style.accentText : UI.Style.iconInk
                    tip: CameraApp.delay > 0 ? qsTr("Timer, %1").arg(window.delayText(CameraApp.delay)) : qsTr("Timer")
                    onClicked: {
                        window.openMenu(timerButton, [0, 3, 10].map(s => ({
                            text: window.delayText(s),
                            checked: CameraApp.delay === s,
                            run: () => CameraApp.delay = s
                        })));
                    }
                }
                Item {
                    width: 6
                    height: 1
                }
                LastShot {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: String(CameraApp.lastShot).length > 0
                    enabled: !window.recording
                    still: window.still
                    onClicked: {
                        if (!CameraApp.openLast()) {
                            window.say(qsTr("That one is no longer there."));
                        }
                    }
                }
            }
        }
    }

    UI.Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 104
    }

    UI.Menu {
        id: menu
    }
}
