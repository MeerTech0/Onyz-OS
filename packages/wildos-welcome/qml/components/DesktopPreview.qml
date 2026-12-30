import QtQuick
import QtQuick.Effects
import WildOS.Welcome
import WildOS.UI as UI

// A small live desktop: the wallpaper with the real taskbar along the
// bottom, drawn at half size.
Item {
    id: preview

    property alias leftAligned: taskbar.leftAligned
    property alias floating: taskbar.floating
    property alias time: taskbar.time
    property alias date: taskbar.date

    readonly property real shrink: 0.55

    Item {
        id: picture
        anchors.fill: parent
        // Not a hidden source beside the effect: the floating panels, shown
        // later under a hidden parent, would never be drawn.
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: corners
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        // Sharp on a screen set to more than 100%.
        layer.textureSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))

        Image {
            anchors.fill: parent
            source: Setup.wallpaper
            sourceSize.width: 1280
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        TaskbarPicture {
            id: taskbar
            shadows: false
            y: parent.height - height * preview.shrink
            width: parent.width / preview.shrink
            height: implicitHeight
            scale: preview.shrink
            transformOrigin: Item.TopLeft
        }
    }

    Rectangle {
        id: corners
        anchors.fill: parent
        radius: UI.Style.radiusMd
        visible: false
        layer.enabled: true
    }

    Rectangle {
        anchors.fill: parent
        radius: UI.Style.radiusMd
        color: "transparent"
        border.width: 1
        border.color: UI.Style.borderControl
    }
}
