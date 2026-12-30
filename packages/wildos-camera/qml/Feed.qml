import QtQuick
import QtMultimedia
import WildOS.Camera

// The picture from one camera, and what is taken from it. Made anew for each
// camera and each attempt, and unmade when the window has no use for it: Qt
// keeps the camera's device open for as long as its Camera object lives, so
// only then does the camera's light go out and the privacy panel clear.
Item {
    id: feed

    required property var device
    // A picture has arrived.
    property bool live: false
    property bool failed: false
    property string photoPath
    readonly property bool recording: maker.recording
    readonly property bool busy: recording || photoPath.length > 0
    readonly property int seconds: maker.seconds
    readonly property url still: maker.still

    signal photoDone(string path)
    signal videoDone(string path)

    function takePhoto(path) {
        photoPath = path;
        if (capture.captureToFile(path) < 0) {
            finishPhoto();
        }
    }
    function finishPhoto() {
        const path = photoPath;
        photoPath = "";
        if (path.length > 0) {
            photoDone(path);
        }
    }
    function startVideo(path) {
        // The microphone is only used while a video is being made.
        maker.start(path, !CameraApp.microphoneOff && devices.audioInputs.length > 0);
    }
    function stopVideo() {
        maker.stop();
    }

    CaptureSession {
        videoOutput: output
        camera: Camera {
            id: camera
            onErrorOccurred: (error, message) => {
                console.warn("Camera:", message);
                feed.failed = true;
            }
        }
        imageCapture: ImageCapture {
            id: capture
            onImageSaved: feed.finishPhoto()
            onErrorOccurred: (id, error, message) => {
                console.warn("Photo:", message);
                feed.finishPhoto();
            }
        }
    }
    VideoMaker {
        id: maker
        sink: output.videoSink
        onDone: path => feed.videoDone(path)
    }
    MediaDevices {
        id: devices
    }

    VideoOutput {
        id: output
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
        transform: Scale {
            origin.x: output.width / 2
            xScale: CameraApp.mirror ? -1 : 1
        }
    }
    Connections {
        target: output.videoSink
        // Unhooked after the first picture, so no script runs for the rest.
        enabled: !feed.live
        function onVideoFrameChanged() {
            if (output.videoSink.videoSize.width > 0) {
                feed.live = true;
            }
        }
    }
    // A camera another app holds can open without a word and stay dark.
    Timer {
        interval: 8000
        running: !feed.live && !feed.failed
        onTriggered: feed.failed = true
    }

    Component.onCompleted: {
        CameraApp.prepare(capture);
        camera.cameraDevice = device;
        camera.cameraFormat = CameraApp.formatFor(device);
        camera.active = true;
    }
}
