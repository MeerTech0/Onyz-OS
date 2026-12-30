import QtQuick
import QtQuick.Layouts
import WildOS.Welcome
import WildOS.UI as UI

// Your files. The drive card names the Windows drive and user folder that
// were found; the list shows each folder's real size, and the copy runs in
// the background once signed in. Without Windows, Look for drives offers the
// folders on a USB drive or another disk instead.
StepPage {
    id: page

    signal next()
    signal back()

    readonly property string found: WindowsImport.state
    readonly property bool ready: found === "found"
    readonly property var source: WindowsImport.sources[WindowsImport.current]
    readonly property bool plain: ready && source !== undefined && source.plain
    readonly property bool started: WindowsImport.started
    readonly property bool tooBig: WindowsImport.selectedBytes > WindowsImport.freeBytes
    readonly property bool picked: ready && WindowsImport.folders.some(f => f.checked)

    title: qsTr("Bring your files across")
    subtitle: ready ? plain ? qsTr("Choose what to copy. Nothing is removed from the drive.")
                            : qsTr("We found Windows on this PC. Choose what to copy. Nothing is removed from Windows.")
        : found === "none" ? WindowsImport.message
        : qsTr("Copy your documents, photos and music from Windows. Nothing is removed from Windows.")
    note: {
        if (!ready || started || !picked)
            return "";
        if (WindowsImport.sizing)
            return qsTr("Working out how much there is to copy.");
        if (tooBig)
            return qsTr("That's more than the %1 free on this computer. Turn something off to make room.").arg(WindowsImport.formatBytes(WindowsImport.freeBytes, true));
        return WindowsImport.estimate();
    }
    noteColor: tooBig && !WindowsImport.sizing ? UI.Style.warning : UI.Style.inkMuted
    Component.onCompleted: focusQuietly(continueButton)

    UI.Card {
        Layout.fillWidth: true

        UI.ListRow {
            wrapTitle: true
            minHeight: 62
            iconName: page.ready ? "drive" : page.found === "locked" ? "lock" : page.found === "error" ? "alert" : "drive"
            title: page.ready ? page.source?.label ?? ""
                : page.found === "scanning" ? qsTr("Looking for drives")
                : page.found === "locked" ? qsTr("Windows is locked")
                : page.found === "error" ? qsTr("Windows can't be read right now")
                : qsTr("Choose a drive")
            description: page.ready ? page.source?.detail ?? ""
                : page.found === "scanning" ? qsTr("This takes a few seconds.")
                : page.found !== "none" ? WindowsImport.message
                : WindowsImport.everyDrive ? qsTr("No drive with folders on it was found. Plug one in and look again.")
                : qsTr("Plug it in, then pick the folders to copy.")

            UI.Button {
                id: chooseButton
                visible: page.ready && WindowsImport.sources.length > 1
                enabled: !page.started
                text: qsTr("Choose another drive")
                dropDown: true
                onClicked: chooser.popup(chooseButton, chooseButton.width - chooser.width, chooseButton.height + 6)
            }

            UI.Button {
                visible: !page.ready || page.plain
                enabled: page.found !== "scanning" && !page.started
                busy: page.found === "scanning"
                text: page.ready ? qsTr("Look again") : qsTr("Look for drives")
                onClicked: WindowsImport.lookForDrives()
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.ready

        Column {
            width: parent.width

            Repeater {
                // By number: the list is new after each change, and rows made
                // again would lose the keyboard and the switch's movement.
                model: WindowsImport.folders.length

                UI.ListRow {
                    id: row

                    required property int index
                    readonly property var modelData: WindowsImport.folders[index] || ({ key: "", name: "", detail: "" })

                    minHeight: 50
                    iconName: modelData.key === "bookmarks" ? "globe" : "folder"
                    title: modelData.name
                    status: modelData.detail ? modelData.detail
                        : modelData.sized ? (modelData.also ? qsTr("%1, also from %2").arg(WindowsImport.formatBytes(modelData.size)).arg(modelData.also) : WindowsImport.formatBytes(modelData.size))
                        : qsTr("Measuring")
                    enabled: modelData.enabled && !page.started

                    UI.Toggle {
                        checked: row.modelData.checked
                        Accessible.name: row.title
                        Accessible.description: row.status
                        onToggled: WindowsImport.setChecked(row.modelData.key, checked)
                    }
                }
            }
        }
    }

    UI.Note {
        Layout.fillWidth: true
        visible: page.ready
        text: WindowsImport.planning ? qsTr("Copies in the background once you are signed in. You get a notification when it is done.")
            : page.started ? qsTr("Copying in the background. You get a notification when it is done.")
            : qsTr("Copies in the background. You get a notification when it is done.")
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            onClicked: page.back()
        },
        UI.Button {
            id: continueButton
            kind: "primary"
            text: qsTr("Continue")
            // Nothing switched on is a choice too: it copies nothing.
            enabled: !page.picked || page.started || (!WindowsImport.sizing && !page.tooBig)
            onClicked: {
                if (page.picked && !page.started) {
                    if (!WindowsImport.start())
                        return;
                }
                page.next();
            }
        }
    ]

    // The other Windows drives and user folders that were found, under the
    // button that opens it. A menu closes on Escape and on a click outside,
    // and takes the arrow keys.
    UI.Menu {
        id: chooser
        minimumWidth: 320
        entries: WindowsImport.sources.map((source, index) => ({
            text: source.plain ? source.label : qsTr("%1, user folder \"%2\"").arg(source.label).arg(source.user),
            icon: "drive",
            checked: index === WindowsImport.current,
            run: () => WindowsImport.choose(index)
        }))
    }
}
