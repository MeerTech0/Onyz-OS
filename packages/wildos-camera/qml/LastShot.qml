import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import WildOS.Camera
import WildOS.UI as UI

// The last photo or video, small; a click opens it.
T.Button {
    id: control

    // The first picture of the last video, if it was made since the start.
    property url still

    implicitWidth: 48
    implicitHeight: 48
    padding: 0
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    Accessible.name: tip.text
    Accessible.role: Accessible.Button

    background: Rectangle {
        radius: UI.Style.radiusSm
        color: "#1b1d22"

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: parent.radius
        }
    }

    contentItem: Item {
        Item {
            anchors.fill: parent
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: corners
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            Image {
                anchors.fill: parent
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize.height: 96
                source: CameraApp.lastIsVideo ? control.still : CameraApp.lastShot
            }
            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(1, 1, 1, control.down ? 0.24 : control.hovered ? 0.14 : 0)
            }
        }
        Rectangle {
            id: corners
            anchors.fill: parent
            radius: UI.Style.radiusSm
            visible: false
            layer.enabled: true
            layer.smooth: true
        }
        Rectangle {
            anchors.centerIn: parent
            visible: CameraApp.lastIsVideo
            width: 24
            height: 24
            radius: 12
            color: Qt.rgba(0, 0, 0, 0.55)
            UI.Icon {
                anchors.centerIn: parent
                name: "play"
                size: 12
                color: "#ffffff"
            }
        }
    }

    UI.Tooltip {
        id: tip
        text: CameraApp.lastIsVideo ? qsTr("Open the last video") : qsTr("Open the last photo")
        side: "above"
        visible: control.hovered && !control.down
    }
}
