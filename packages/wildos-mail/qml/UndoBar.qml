import QtQuick
import QtQuick.Layouts
import WildOS.Mail
import WildOS.UI as UI

// The bar after deleting, archiving or moving (MailMsDelete.dc): what
// happened, Undo, and the Ctrl Z that does the same. It rises from the
// bottom, stays six seconds (longer while the pointer is on it) and drops
// away again. Deleting never asks first.
Rectangle {
    id: bar

    property string text

    function show(message) {
        text = message;
        shown = true;
        hideTimer.restart();
    }

    property bool shown: false

    implicitWidth: Math.min(row.implicitWidth + 32, 560)
    implicitHeight: 48
    radius: UI.Style.radiusMd
    // Drawn with its shadow below, so it floats over the list as Windows
    // toasts do rather than looking pasted on.
    color: "transparent"
    opacity: UI.Style.clamp01(rise.value * 2)
    visible: opacity > 0
    UI.Spring {
        id: rise
        motion: bar.shown ? UI.Style.springBar : UI.Style.springOpen
        to: bar.shown ? 1 : 0
    }
    transform: Translate {
        y: (1 - rise.value) * 64
    }
    UI.BoxShadow {
        anchors.fill: parent
        z: -1
        radius: bar.radius
        surfaceColor: UI.Style.glassMenu
        borderWidth: 1
        borderColor: UI.Style.borderMenu
        color: UI.Style.shadowFlyout
        verticalOffset: 8
        blurMax: 24
    }
    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    HoverHandler {
        onHoveredChanged: hovered ? hideTimer.stop() : hideTimer.restart()
    }

    Timer {
        id: hideTimer
        interval: 6000
        onTriggered: bar.shown = false
    }

    // Nothing to put back any more (undone with Ctrl Z, say): the bar goes.
    Connections {
        target: MailEngine
        function onUndoChanged() {
            if (!MailEngine.canUndo) {
                bar.shown = false;
            }
        }
    }

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        x: 16
        width: parent.width - 32
        spacing: 12

        UI.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: 360
            text: bar.text
            elide: Text.ElideRight
        }
        UI.Button {
            size: "small"
            text: qsTr("Undo")
            onClicked: {
                bar.shown = false;
                MailEngine.undo();
            }
        }
        UI.ShortcutKeys {
            keys: ["Ctrl", "Z"]
        }
    }
}
