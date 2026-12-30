import QtQuick
import QtQuick.Window
import WildOS.UI as UI

// One of Onyz OS's own pictures, a different one each day, for a screen with
// nothing else to show: never the person's wallpaper, which may be a family
// photo they don't want behind their mail. It is read at the size it is
// shown, darkened for the words over it, and let go of when it isn't on
// screen. Without the pictures (they come with the desktop's own files) a
// plain dusk stands in.
Item {
    id: day

    // Off, nothing is loaded and what was is freed.
    property bool active: visible
    // The part of this item the picture shows through, and its corners.
    property rect opening: Qt.rect(0, 0, width, height)
    property real radius: 0
    property real zoom: 1
    // How dark it is all over, and how much darker towards the foot.
    property real shade: 0.3
    property real foot: 0.4
    readonly property bool ready: picture.status === Image.Ready
    readonly property size pictureSize: Qt.size(picture.implicitWidth, picture.implicitHeight)
    readonly property bool drawn: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown

    readonly property var names: ["llandudno", "misty-lake-sunrise", "snowdonia", "white-dunes", "fog-ridges",
        "penmaenpool", "storm-lake", "ogmore-by-sea", "fog-ridges-evening"]
    property date date: new Date()
    readonly property int number: Math.floor(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()) / 86400000)
    // How many pictures were missing before one was found.
    property int missing: 0
    onNumberChanged: missing = 0

    // Read a little larger than needed and only again once that is outgrown,
    // so resizing the window doesn't read it at every step.
    property size readAt: Qt.size(0, 0)
    function fit() {
        const w = Math.ceil(width * Screen.devicePixelRatio / 256) * 256;
        const h = Math.ceil(height * Screen.devicePixelRatio / 256) * 256;
        if (active && w > 0 && h > 0 && (w > readAt.width || h > readAt.height)) {
            readAt = Qt.size(Math.max(w, readAt.width), Math.max(h, readAt.height));
        }
    }
    onWidthChanged: fit()
    onHeightChanged: fit()
    onActiveChanged: {
        if (active) {
            date = new Date();
            missing = 0;
            fit();
        } else {
            readAt = Qt.size(0, 0);
        }
    }
    Component.onCompleted: fit()

    readonly property real darkness: UI.Style.dark ? shade + 0.16 : shade

    Item {
        x: day.opening.x
        y: day.opening.y
        width: day.opening.width
        height: day.opening.height
        clip: !day.drawn

        Rectangle {
            anchors.fill: parent
            radius: day.radius
            visible: !(shown.visible && shown.opacity === 1)
            gradient: Gradient {
                GradientStop { position: 0; color: "#22364f" }
                GradientStop { position: 1; color: "#141b27" }
            }
        }
        Image {
            id: picture
            x: -day.opening.x
            y: -day.opening.y
            width: day.width
            height: day.height
            visible: !day.drawn && day.ready
            asynchronous: true
            cache: false
            retainWhileLoading: true
            fillMode: Image.PreserveAspectCrop
            sourceSize: day.readAt
            source: day.active && day.readAt.width > 0 && day.missing < day.names.length
                ? "file:///usr/share/wallpapers/WildOS-" + day.names[(day.number + day.missing) % day.names.length] + "/contents/images/5120x2880.webp" : ""
            onStatusChanged: if (status === Image.Error) Qt.callLater(() => day.missing += 1)
        }
        Rectangle {
            anchors.fill: parent
            visible: picture.visible
            color: Qt.rgba(0, 0, 0, Math.min(1, day.darkness + day.foot * 0.4))
        }
        ShaderEffect {
            id: shown
            anchors.fill: parent
            visible: day.drawn && width > 0 && height > 0
            opacity: day.ready ? 1 : 0
            Behavior on opacity {
                NumberAnimation { duration: UI.Style.motionNormal; easing: UI.Style.easeOut }
            }
            readonly property var source: picture
            readonly property size itemSize: Qt.size(width, height)
            readonly property point offset: Qt.point(day.opening.x, day.opening.y)
            readonly property size stage: Qt.size(Math.max(1, day.width), Math.max(1, day.height))
            readonly property size artSize: Qt.size(Math.max(1, day.pictureSize.width), Math.max(1, day.pictureSize.height))
            readonly property real zoom: day.zoom
            readonly property real radius: Math.max(0.01, day.radius)
            readonly property real shade: day.darkness
            readonly property real foot: day.foot
            fragmentShader: "shaders/daypicture.frag.qsb"
        }
    }
}
