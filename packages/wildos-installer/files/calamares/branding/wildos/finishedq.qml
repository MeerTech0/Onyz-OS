/* Finished. Restart now, the only button, is in the
 * footer (calamares-navigation.qml); it waits until the recovery key is
 * saved to a USB stick or written down, because the key exists nowhere else:
 * it is never written to the installed disk. If the install failed, the
 * page says where it stopped and what Calamares' own error was.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

Item {
    id: page

    property bool failed: config.failed
    property string problem: [plain(config.failureMessage), plain(config.failureDetails)].filter(text => text !== "").join("\n")
    property bool keptOther: false
    property bool keptWindows: false
    property bool keyAdded: false
    property bool keyAsked: false
    property bool wroteDown: false
    property bool choosingDrive: false
    property string saveProblem: ""
    readonly property bool keyPending: keyAdded && !Installer.keySaved
    // How far it got, as show.qml's stages.
    property int stage: 0
    property bool logSaved: false

    // Calamares marks the details up with HTML, such as a failed command in
    // italics.
    function plain(html) {
        return String(html || "").replace(/<br\s*\/?>|<\/p>/gi, "\n").replace(/<[^>]+>/g, "")
            .replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, "\"").replace(/&amp;/g, "&").trim();
    }

    // A failed install must never restart on its own when the window closes.
    function holdRestartIfFailed() {
        if (failed)
            config.restartNowWanted = false;
    }
    onFailedChanged: {
        holdRestartIfFailed();
        logSaved = failed && Installer.saveLog();
        stage = Number(Global.value("wildosStage")) || 0;
    }
    Component.onCompleted: {
        Installer.finished = config;
        holdRestartIfFailed();
    }

    function onActivate() {
        var plan = Global.value("wildosPlan") || {};
        keptOther = plan.mode !== "erase" && (plan.other || "") !== "";
        keptWindows = plan.other === "Windows";
        keyAsked = !!Global.value("wildosRecovery");
        keyAdded = keyAsked && !!Global.value("wildosRecoveryAdded");
        holdRestartIfFailed();
        stage = Number(Global.value("wildosStage")) || 0;
    }

    // Scrolls when the words need more than the page, and sits in the
    // middle when they do not.
    WPage {
        id: done
        visible: !page.failed
        anchors.fill: parent
        centred: true
        title: qsTr("Onyz OS is installed")
        subtitle: page.keyPending ? qsTr("One thing before you restart. Keep this key somewhere other than this PC.")
            // Remove everything starts the installer from the PC's own disk,
            // so there is no USB stick to take out.
            : Installer.startMode === "recovery" ? qsTr("Restart now. Next you create your account and join Wi-Fi.")
            : page.keptOther ? qsTr("Take the USB stick out, then restart. Next you create your account, join Wi-Fi and bring your files across.")
            : qsTr("Take the USB stick out, then restart. Next you create your account and join Wi-Fi.")

        UI.Card {
            visible: page.keyPending
            Layout.fillWidth: true
            clipContent: false
            padding: 16

            contentItem: Item {
                implicitHeight: key.implicitHeight
                TextEdit {
                    id: key
                    anchors.centerIn: parent
                    // Two lines of three groups, which is how it is easiest to copy.
                    text: Installer.recoveryKey.split("-").slice(0, 3).join("-") + "-\n" + Installer.recoveryKey.split("-").slice(3).join("-")
                    readOnly: true
                    selectByMouse: true
                    color: UI.Style.ink
                    selectionColor: UI.Style.accentSelected
                    selectedTextColor: UI.Style.ink
                    font.family: "monospace"
                    font.pixelSize: 20
                    font.letterSpacing: 1
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Your recovery key")
                    Accessible.description: Installer.recoveryKey
                }
            }
        }
        UI.Label {
            visible: page.keyPending
            Layout.fillWidth: true
            text: qsTr("It unlocks the disk if you forget your password. This is the only time it is shown.")
            color: UI.Style.inkStatus
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }

        WCard {
            visible: page.keyPending && page.choosingDrive

            Repeater {
                model: Installer.drives
                delegate: UI.ListRow {
                    id: drive
                    required property var modelData
                    wrapTitle: true
                    title: modelData.name
                    //: Beside the name of a USB stick. %1 is its size.
                    description: qsTr("%1, plugged in").arg(modelData.size)
                    UI.Button {
                        text: qsTr("Save here")
                        Accessible.description: drive.title
                        onClicked: {
                            page.saveProblem = Installer.saveKey(drive.modelData.device);
                            if (page.saveProblem === "")
                                page.choosingDrive = false;
                        }
                    }
                }
            }
            UI.ListRow {
                visible: Installer.drives.length === 0
                wrapTitle: true
                title: qsTr("No USB stick found")
                description: qsTr("Plug one in, other than the one Onyz OS is on, then press Look again.")
                UI.Button {
                    text: qsTr("Look again")
                    onClicked: Installer.refreshDrives()
                }
            }
        }
        UI.Note {
            visible: page.keyPending && page.saveProblem !== ""
            Layout.fillWidth: true
            kind: "warning"
            text: page.saveProblem
        }

        // Side by side, or one under the other where the words are long.
        Flow {
            visible: page.keyPending
            Layout.fillWidth: true
            spacing: 10
            WButton {
                text: qsTr("Save to a USB stick")
                onClicked: {
                    page.saveProblem = "";
                    Installer.refreshDrives();
                    page.choosingDrive = true;
                }
            }
            WButton {
                text: qsTr("I've written it down")
                onClicked: {
                    page.wroteDown = true;
                    Installer.keySaved = true;
                }
            }
        }

        UI.Note {
            visible: page.keyAdded && Installer.keySaved
            Layout.fillWidth: true
            kind: "ok"
            text: page.wroteDown ? qsTr("You wrote down your recovery key.") : qsTr("Your recovery key was saved to the USB stick.")
        }
        UI.Note {
            visible: page.keyAsked && !page.keyAdded
            Layout.fillWidth: true
            kind: "warning"
            text: qsTr("The recovery key could not be added, so only your disk password unlocks the disk.")
        }
        UI.Note {
            visible: page.keptOther
            Layout.fillWidth: true
            text: page.keptWindows ? qsTr("When the PC starts, a menu lets you choose Onyz OS or Windows.")
                                   : qsTr("When the PC starts, a menu lets you choose Onyz OS or your other system.")
        }
    }

    WPage {
        visible: page.failed
        anchors.fill: parent
        title: qsTr("The install did not finish")
        subtitle: [qsTr("It stopped while preparing the disk. Nothing was added to the start-up menu."),
                   qsTr("It stopped while locking the disk with your password. Nothing was added to the start-up menu."),
                   qsTr("It stopped while copying system files. Nothing was added to the start-up menu."),
                   qsTr("It stopped while applying your choices. Nothing was added to the start-up menu."),
                   qsTr("It stopped while setting up the start-up menu.")][Math.min(4, page.stage)]

        WCard {
            WCheck {
                result: "bad"
                title: qsTr("What went wrong")
                description: page.problem
            }
            UI.ListRow {
                wrapTitle: true
                title: qsTr("What to try")
                // Copying is where a bad stick shows.
                description: page.stage === 2 ? qsTr("Use a different USB port, or make the stick again on another computer, then start over.")
                                              : qsTr("Start over. If it stops in the same place, ask for help at wildos.io and send the log.")
            }
            UI.ListRow {
                wrapTitle: true
                title: qsTr("Full details")
                description: page.logSaved ? qsTr("Saved as installation.log in the Home folder of this session.")
                                           : qsTr("The log says what the installer did, step by step.")
                UI.Button {
                    text: qsTr("Open the log")
                    onClicked: Installer.openHelp("log", Qt.resolvedUrl("HelpPanel.qml"))
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
