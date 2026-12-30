import QtQuick
import WildOS.UI as UI

// UI.SegmentButton for a strip whose chosen fill is a UI.SegmentFill, so it
// draws only its hover itself.
UI.SegmentButton {
    id: choice

    checkable: false

    background: Rectangle {
        radius: UI.Style.radiusSm
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }
        color: choice.lit && !choice.down ? UI.Style.surfaceHover : UI.Style.surfaceHoverClear

        UI.FocusRing {
            visible: choice.visualFocus
            targetRadius: parent.radius
        }
    }
}
