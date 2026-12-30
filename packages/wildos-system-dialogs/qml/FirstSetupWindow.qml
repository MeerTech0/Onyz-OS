import QtQuick
import QtQuick.Window
import WildOS.UI as UI
import WildOS.SystemDialogs
import WildOS.SystemDialogs.Backend

// The window of Finishing your setup: in the bottom right corner above the
// taskbar, over windows without taking the keyboard, so the PC can be used
// while it runs. The clear margin holds the card's shadow; clicks there go
// to what is underneath.
Window {
    id: window

    readonly property int margin: 28

    visible: false
    color: "transparent"
    width: card.implicitWidth + margin * 2
    height: card.implicitHeight + margin * 2
    title: card.title

    // Without layer-shell (X11) the corner is placed by hand.
    x: screen ? screen.virtualX + screen.desktopAvailableWidth - width : 0
    y: screen ? screen.virtualY + screen.desktopAvailableHeight - height : 0

    Surface {
        id: surface
        window: window
        role: "corner"
        scope: "wildos-first-setup"
        activates: false
        blurRect: Qt.rect(card.x, card.y, card.width, card.height)
        blurRadius: UI.Style.radiusLg
    }

    FirstSetupCard {
        id: card
        x: window.margin
        y: window.margin + lift
        width: implicitWidth
        height: implicitHeight
        opacity: 0

        property real lift: UI.Style.travelSmall

        items: FirstSetup.items
        online: FirstSetup.online
        finished: FirstSetup.finished
        failed: FirstSetup.failed
        restartDue: FirstSetup.restartDue
        progress: FirstSetup.progress

        onRetryRequested: FirstSetup.retry()
        onHideRequested: FirstSetup.hide()
        onCloseRequested: FirstSetup.close()
        onRestartRequested: FirstSetup.restartNow()

        states: State {
            name: "in"
            when: FirstSetup.shown
            PropertyChanges { card.opacity: 1; card.lift: 0 }
        }
        transitions: [
            Transition {
                to: "in"
                NumberAnimation { properties: "opacity,lift"; duration: UI.Style.motionNormal; easing: UI.Style.easeOut }
            },
            Transition {
                from: "in"
                SequentialAnimation {
                    NumberAnimation { properties: "opacity,lift"; duration: UI.Style.motionFast; easing.type: UI.Style.easeExit }
                    ScriptAction { script: surface.hide() }
                }
            }
        ]
    }

    Component.onCompleted: {
        if (FirstSetup.shown) {
            surface.show();
        }
    }

    Connections {
        target: FirstSetup
        function onShownChanged() {
            if (FirstSetup.shown) {
                surface.show();
            }
        }
    }
}
