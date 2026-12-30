import QtQuick

// Drags an app out of Start: let go on the desktop, it gets a shortcut
// there, as "Add to desktop" makes. Only the Onyz OS desktop knows what is
// dragged, so letting go anywhere else does nothing.
Item {
    id: out

    required property var launcher
    readonly property bool active: Drag.active

    // held says whether the button is still down: the picture takes a
    // moment to make, and a drag begun after the button went up never ends.
    function start(favoriteId: string, icon: Item, held: var): bool {
        if (out.Drag.active || !favoriteId.endsWith(".desktop")) {
            return false;
        }
        out.Drag.mimeData = { "application/x-wildos-app": favoriteId };
        return icon.grabToImage(result => {
            if (!held()) {
                return;
            }
            out.Drag.imageSource = result.url;
            out.Drag.hotSpot = Qt.point(icon.width / 2, icon.height / 2);
            out.Drag.active = true;
        });
    }

    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.LinkAction
    Drag.proposedAction: Qt.LinkAction
    Drag.onDragFinished: dropAction => {
        out.Drag.active = false;
        if (dropAction !== Qt.IgnoreAction) {
            out.launcher.close();
        }
    }
}
