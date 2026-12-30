import QtQuick
import QtQuick.Templates as T

// How Dialog opens and closes, for a dialog that draws itself: it grows
// out of the button that asked for it and goes back to it. The dialog binds
// its enter, exit and opacity to these.
QtObject {
    id: opening

    required property T.Popup popup
    readonly property real opacity: Style.reducedMotion ? 1 : Style.clamp01(growth.value * 2.6)
    property bool wanted: false

    readonly property Spring growth: Spring {
        motion: opening.wanted ? Style.springDialog : Style.springDialogAway
        to: opening.wanted ? 1 : 0
    }
    readonly property GrowFrom origin: GrowFrom {
        target: opening.popup.contentItem?.parent ?? null
        progress: Style.reducedMotion ? 1 : opening.growth.value
    }
    readonly property Connections watcher: Connections {
        target: opening.popup
        function onAboutToShow() {
            if (!opening.popup.visible || !opening.wanted) {
                opening.origin.locate();
            }
        }
        function onAboutToHide() {
            opening.origin.relocate();
        }
        function onClosed() {
            opening.wanted = false;
            opening.growth.jump(0);
        }
    }

    readonly property Transition enter: Transition {
        ScriptAction { script: opening.wanted = true }
    }
    readonly property Transition exit: Transition {
        SequentialAnimation {
            ScriptAction { script: opening.wanted = false }
            PauseAnimation { duration: Style.settleTime(Style.springDialogAway) }
        }
    }
}
