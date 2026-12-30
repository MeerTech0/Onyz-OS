import QtQuick
import WildOS.UI as UI
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

// The hover label of a taskbar item: one plain line of 12 px text, as
// Windows shows. It has to leave the taskbar's window, which is only as
// tall as the bar, and only Plasma's tooltip can do that, so it carries a
// Onyz OS label. Fills the item it is declared in.
PlasmaCore.ToolTipArea {
    id: tip

    property string text

    // Shows the label by itself for a moment, with nobody pointing at it.
    function present(ms: int): void {
        showToolTip();
        presented.interval = ms;
        presented.restart();
    }

    Timer {
        id: presented
        onTriggered: if (!tip.containsMouse) tip.hideToolTip()
    }

    anchors.fill: parent
    active: text.length > 0
    mainText: text
    textFormat: Text.PlainText
    // The taskbar's own edge, so the tip opens away from it.
    location: Style.vertical ? (Style.leftEdge ? PlasmaCore.Types.LeftEdge : PlasmaCore.Types.RightEdge) : Plasmoid.location
    // Plasma sizes the tooltip to whole pixels and the label's own width is
    // a fraction more, which was enough to cut the end off the text. So the
    // size is rounded up and the label never shortens itself.
    mainItem: Item {
        id: tipContent

        readonly property var tipWindow: Window.window

        implicitWidth: Math.ceil(tipLabel.implicitWidth)
        implicitHeight: Math.ceil(tipLabel.implicitHeight)

        UI.Label {
            id: tipLabel
            leftPadding: 8
            rightPadding: 8
            topPadding: 6
            bottomPadding: 6
            size: 12
            elide: Text.ElideNone
            text: tip.text
        }

        // Every tip shares one window, resized from label to label. NVIDIA's
        // driver can draw the first frame after that at the size before, so
        // the label came out stretched and cut off, and as nothing in it
        // moves no other frame followed (#652). Two more are asked for.
        Connections {
            target: tipContent.tipWindow
            function onWidthChanged() { redraw.again(); }
            function onHeightChanged() { redraw.again(); }
            function onVisibleChanged() { redraw.again(); }
        }

        Timer {
            id: redraw

            property int left: 0

            function again() {
                left = 2;
                restart();
            }

            interval: 40
            onTriggered: {
                if (!tipContent.tipWindow || !tipContent.tipWindow.visible) return;
                tipContent.tipWindow.update();
                if (--left > 0) restart();
            }
        }
    }
}
