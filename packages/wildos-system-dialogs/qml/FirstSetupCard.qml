import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import WildOS.UI as UI

// "Finishing your setup" (the installer's Your setup board, After the
// first sign-in): one quiet card that finishes what was chosen in the
// installer while the PC is in use. A bar for the whole, then a row for
// each thing with what it is doing: "About 2 min" for the one under way,
// "Waiting" for the rest, "Needs one restart" for anti-cheat. Something
// that didn't work says where it lives in Settings, with Try again, and so
// does one left waiting for the person (Windows mode without the licence
// terms accepted in the installer).
//
// items: [{id, app, state, minutes, percent, restart, needs}], as first-setup
// writes them (FirstSetup in the backend).
Item {
    id: card

    property var items: []
    property bool online: true
    property bool finished: false
    property bool failed: false
    property bool restartDue: false
    property real progress: 0

    readonly property string title: finished ? qsTr("Your setup is finished") : qsTr("Finishing your setup")

    signal retryRequested()
    signal hideRequested()
    signal closeRequested()
    signal restartRequested()

    implicitWidth: 400
    implicitHeight: column.implicitHeight + 32

    UI.BoxShadow {
        anchors.fill: parent
        radius: UI.Style.radiusLg
        surfaceColor: UI.Style.glassDialog
        borderWidth: 1
        borderColor: UI.Style.borderGlass
        color: UI.Style.shadowFlyout
        verticalOffset: 12
        blur: 1.0
        blurMax: 40
    }

    function itemName(item: var): string {
        switch (item.id) {
        case "browser": return item.app || qsTr("Browser");
        case "steam": return qsTr("Steam and 32-bit support");
        case "heroic": return qsTr("Heroic, for Epic Games and GOG");
        case "anticheat": return qsTr("Anti-cheat");
        case "windows": return qsTr("Windows programs");
        }
        return "";
    }

    function itemState(item: var): string {
        if (item.state === "failed") {
            return qsTr("Didn't finish");
        }
        if (item.id === "anticheat" && (item.state !== "done" || item.restart)) {
            return qsTr("Needs one restart");
        }
        if (item.state === "done") {
            return qsTr("Done");
        }
        if (item.state === "working") {
            return qsTr("About %1 min").arg(Math.max(1, item.minutes || 1));
        }
        return qsTr("Waiting");
    }

    // Where the thing lives afterwards, for one that didn't work, and for
    // anti-cheat the firmware steps only Settings can walk through.
    function itemNote(item: var): string {
        if (item.state === "failed") {
            switch (item.id) {
            case "browser": return qsTr("Try again, or get it from the Store.");
            case "windows": return qsTr("Try again, or set it up in Settings, Windows apps.");
            default: return qsTr("Try again, or set it up in Settings, Gaming.");
            }
        }
        if (item.needs === "settings") {
            return qsTr("Set it up in Settings, Windows apps.");
        }
        if (item.id === "anticheat" && item.state === "done") {
            return qsTr("Some games also need Secure Boot, in Settings, Gaming.");
        }
        return "";
    }

    // The design's clock, which the shared icon set doesn't have.
    component Clock: Item {
        id: clock
        property color ink: UI.Style.iconInk
        implicitWidth: 16
        implicitHeight: 16

        Shape {
            width: 24
            height: 24
            preferredRendererType: Shape.CurveRenderer
            transform: Scale {
                xScale: 16 / 24
                yScale: 16 / 24
            }

            ShapePath {
                strokeColor: clock.ink
                strokeWidth: 2
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg {
                    path: "M3 12A9 9 0 1 0 21 12A9 9 0 1 0 3 12ZM12 7v5l3 2"
                }
            }
        }
    }

    ColumnLayout {
        id: column
        x: 18
        y: 16
        width: parent.width - 36
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            UI.Label {
                Layout.fillWidth: true
                text: card.title
                size: 15
                font.weight: UI.Style.weightSemiBold
                Accessible.role: Accessible.Heading
            }

            UI.IconButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                visible: !card.finished
                iconName: "minus"
                tip: qsTr("Hide")
                onClicked: card.hideRequested()
            }
        }

        InstallBar {
            Layout.fillWidth: true
            value: card.progress
            waiting: card.failed || !card.online
        }

        Repeater {
            model: card.items

            delegate: ColumnLayout {
                id: row

                required property var modelData
                readonly property string note: card.itemNote(modelData)
                readonly property color ink: modelData.state === "failed" ? UI.Style.warning
                    : modelData.state === "done" ? InstallInk.done
                    : modelData.state === "working" ? UI.Style.accent : InstallInk.faint

                Layout.fillWidth: true
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Item {
                        implicitWidth: 16
                        implicitHeight: 16

                        UI.Icon {
                            visible: row.modelData.state !== "waiting"
                            name: row.modelData.state === "done" ? "check"
                                : row.modelData.state === "failed" ? "warning" : "download"
                            size: 16
                            color: row.ink
                        }

                        Clock {
                            visible: row.modelData.state === "waiting"
                            ink: row.ink
                        }
                    }

                    UI.Label {
                        Layout.fillWidth: true
                        text: card.itemName(row.modelData)
                        size: 14
                        color: row.modelData.state === "waiting" ? InstallInk.muted : UI.Style.ink
                    }

                    UI.Label {
                        text: card.itemState(row.modelData)
                        size: 13
                        color: row.modelData.state === "failed" ? UI.Style.warning : InstallInk.faint
                    }
                }

                UI.Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    visible: row.note.length > 0
                    text: row.note
                    size: 12
                    color: InstallInk.muted
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
            }
        }

        UI.Label {
            Layout.fillWidth: true
            text: card.finished ? (card.restartDue ? qsTr("Anti-cheat starts working after a restart. Open apps are asked to save first.")
                                                   : qsTr("Everything you chose when installing is ready."))
                : card.online ? qsTr("You can use the PC while this runs.")
                : qsTr("Waiting for the internet. You can use the PC while this runs.")
            size: 13
            color: InstallInk.faint
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            visible: card.failed || card.finished
            spacing: 10

            Item {
                Layout.fillWidth: true
            }

            UI.Button {
                visible: card.finished
                text: card.restartDue ? qsTr("Later") : qsTr("Close")
                size: "small"
                onClicked: card.closeRequested()
            }

            UI.Button {
                visible: card.finished && card.restartDue
                kind: "primary"
                text: qsTr("Restart now")
                size: "small"
                onClicked: card.restartRequested()
            }

            UI.Button {
                visible: card.failed && !card.finished
                kind: "primary"
                text: qsTr("Try again")
                size: "small"
                onClicked: card.retryRequested()
            }
        }
    }
}
