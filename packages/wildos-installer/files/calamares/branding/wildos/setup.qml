/* Your setup (notesqml@setup): plain questions about how the PC will be
 * used, then one screen for each yes that needs details. Calamares cannot
 * add steps while it runs, so the screens live in this one step and
 * Installer.setupPage says which is showing; the sidebar names each under
 * the step and the footer's Continue and Back move between them first.
 *
 * The answers live in Installer.setup, shared with the sidebar, footer and
 * Ready to install. They go to global storage as wildosSetup for the
 * wildossetup job, which removes unwanted apps, turns on 32-bit support and
 * leaves the rest for the first sign-in (docs/installer-setup-contract.md).
 *
 * The PC's own facts (memory, virtualisation, licence, how it was started)
 * come from check-computer through Installer.machine.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

WPage {
    id: page

    readonly property var s: Installer.setup
    readonly property var m: Installer.machine
    readonly property int memory: m.memoryGB || 0
    // Windows mode needs 8 GB; below that the question cannot be answered yes.
    readonly property bool lowMemory: memory > 0 && memory < 8
    readonly property string termsUrl: "https://www.microsoft.com/en-us/useterms/retail/windows/11/useterms_retail_windows_11_english.htm"
    // Continue on the Windows programs screen waits for the terms when
    // Windows is to be set up with nobody at the PC (calamares-navigation.qml).
    readonly property bool windowsReady: !s.wm || s.wmWhen !== "now" || !!s.wmTerms
    onWindowsReadyChanged: Installer.setupBlocked = !windowsReady
    readonly property var packageOf: ({ write: "wildos-write", tables: "wildos-tables", slides: "wildos-slides",
                                        mail: "wildos-mail", notes: "wildos-notes" })

    readonly property var apps: [
        { id: "write", name: qsTr("Write"), detail: qsTr("Documents") },
        { id: "tables", name: qsTr("Tables"), detail: qsTr("Spreadsheets") },
        { id: "slides", name: qsTr("Slides"), detail: qsTr("Presentations") },
        { id: "mail", name: qsTr("Mail and Calendar"), detail: qsTr("Email, events, people and tasks") },
        { id: "notes", name: qsTr("Notes"), detail: qsTr("Quick notes and lists") }
    ]
    readonly property var yesNo: [{ value: false, text: qsTr("No") }, { value: true, text: qsTr("Yes") }]

    title: ({ ask: qsTr("Your setup"), win: qsTr("Windows programs"), game: qsTr("Games"), apps: qsTr("Apps") })[Installer.setupPage] || ""
    subtitle: ({ ask: qsTr("Five questions. Any answer can be changed later in Settings."),
                 win: qsTr("A real copy of Windows runs out of sight. Its programs appear in Start like any other app."),
                 game: qsTr("Pick where your games come from. Onyz OS installs those and turns on what they need."),
                 apps: qsTr("Turn off anything you don't want. It all stays in the Store.") })[Installer.setupPage] || ""

    function set(key, value) {
        var next = Object.assign({}, Installer.setup);
        next[key] = value;
        Installer.setup = next;
        store();
    }
    function setPick(id, on) {
        var pick = Object.assign({}, s.pick || {});
        pick[id] = on;
        set("pick", pick);
    }

    // First visit: the answers a person who presses Continue straight away
    // gets. A PC under 8 GB starts on Light on memory. How much it has is
    // known once the checks are done, which the page before waits for.
    function defaults() {
        if (s.ready)
            return;
        var pick = {};
        for (var i = 0; i < apps.length; ++i)
            pick[apps[i].id] = true;
        Installer.setup = { ready: true, wm: false, gm: false, apps: "all", br: "Brave",
                            feel: lowMemory ? "light" : "full", steam: true, heroic: false, ac: false,
                            wmMem: 4, wmWhen: "now", pick: pick };
    }

    function removedApps() {
        var out = [];
        for (var i = 0; i < apps.length; ++i) {
            var id = apps[i].id;
            if (s.apps === "none" || (s.apps === "pick" && !(s.pick || {})[id]))
                out.push(packageOf[id]);
        }
        return out;
    }

    function store() {
        var wm = !!s.wm && !lowMemory;
        var gm = !!s.gm;
        var answers = {
            windows: wm,
            games: gm,
            needGB: wm ? 85 : 40,
            removeApps: removedApps(),
            firstSetup: {
                version: 1,
                browser: (s.br || "Brave").toLowerCase(),
                memory: s.feel === "light" ? "save" : "speed",
                steam: gm && !!s.steam,
                heroic: gm && !!s.heroic,
                anticheat: gm && !!s.ac,
                windows: wm ? s.wmWhen : "no",
                windowsMemoryGB: s.wmMem || 4,
                windowsTerms: wm && s.wmWhen === "now" && !!s.wmTerms
            }
        };
        Global.insert("wildosSetup", answers);
        // Calamares hands a nested script object to its Python jobs as
        // nothing at all, so the wildossetup job reads this copy instead.
        Global.insert("wildosSetupJson", JSON.stringify(answers));
    }

    function onActivate() {
        if (!Installer.checking && Object.keys(Installer.machine).length === 0)
            Installer.runChecks();
        defaults();
        store();
        toTop();
    }
    function onLeave() { store(); }

    Connections {
        target: Installer
        function onSetupPageChanged() { page.toTop(); }
        // The checks finish after the page is first shown on a slow PC.
        function onChecksChanged() {
            if (page.lowMemory && page.s.wm)
                page.set("wm", false);
            else
                page.store();
        }
    }

    component Choice: UI.Segments {
        property string key
        current: page.s[key]
        onPicked: value => page.set(key, value)
    }
    component Switch: UI.Toggle {
        property string key
        text: ""
        checked: !!page.s[key]
        onToggled: page.set(key, checked)
    }

    // The questions.
    WCard {
        visible: Installer.setupPage === "ask"

        UI.ListRow {
            question: true
            title: qsTr("Do you want to run Windows programs?")
            description: page.lowMemory ? qsTr("This PC has %1 GB of memory and this needs 8 GB, so it can't be turned on here.").arg(page.memory)
                                        : qsTr("Such as Microsoft Office, using a real copy of Windows in the background. Takes 45 GB of disk and a Windows 11 Pro licence.")
            Choice {
                key: "wm"
                current: !!page.s.wm && !page.lowMemory
                model: [page.yesNo[0], { value: true, text: page.yesNo[1].text, enabled: !page.lowMemory }]
            }
        }
        UI.ListRow {
            question: true
            title: qsTr("Do you want to play games?")
            description: qsTr("Sets this PC up for Steam. Most Windows games run here without Windows.")
            Choice {
                key: "gm"
                current: !!page.s.gm
                model: page.yesNo
            }
        }
        UI.ListRow {
            question: true
            title: qsTr("Do you want the Onyz OS office apps?")
            description: qsTr("Write, Tables, Slides, Mail and Calendar, and Notes. Music, Videos, PDF and Capture come either way.")
            Choice {
                key: "apps"
                //: The choices beside "Do you want the Onyz OS office apps?"
                model: [{ value: "all", text: qsTr("All") }, { value: "pick", text: qsTr("Let me choose") },
                        //: One of the choices beside "Do you want the Onyz OS office apps?"
                        { value: "none", text: qsTr("None") }]
            }
        }
        UI.ListRow {
            question: true
            title: qsTr("Which browser do you want?")
            description: page.s.br === "Brave" ? qsTr("Brave is built in and blocks adverts and trackers.")
                                               : qsTr("%1 is installed when you first sign in and becomes your default.").arg(page.s.br)
            Choice {
                key: "br"
                model: ["Brave", "Firefox", "Vivaldi", "Opera", "Chrome"].map(name => ({ value: name, text: name }))
            }
        }
        UI.ListRow {
            question: true
            title: qsTr("How should Onyz OS run?")
            description: page.s.feel === "light" ? qsTr("Less running in the background, and memory compressed when idle. Best on older PCs.")
                                                 : qsTr("Glass, animations and widgets, tuned for speed. Best with 8 GB of memory or more.")
            Choice {
                key: "feel"
                model: [{ value: "full", text: qsTr("Full experience") }, { value: "light", text: qsTr("Light on memory") }]
            }
        }
    }

    // Windows programs.
    Group {
        visible: Installer.setupPage === "win"
        heading: qsTr("Can this PC do it?")

        WCard {
            WCheck {
                result: page.memory >= 8 ? "ok" : "warn"
                title: qsTr("Memory")
                description: qsTr("%1 GB in this PC. It needs 8 GB.").arg(page.memory)
            }
            WCheck {
                result: page.m.virtualisation ? "ok" : "warn"
                title: qsTr("Virtualisation")
                description: page.m.virtualisation ? qsTr("Switched on.")
                                                   : qsTr("Switched off in this PC's firmware. It has to be on first, and takes a minute.")
                help: page.m.virtualisation ? "" : "virtualisation"
            }
            WCheck {
                result: page.m.licence === "pro" || page.m.licence === "firmware" ? "ok" : "warn"
                title: qsTr("Windows licence")
                description: page.m.licence === "pro" ? qsTr("This PC came with Windows 11 Pro, so its own licence is used. Nothing to buy.")
                    : page.m.licence === "home" ? qsTr("This PC came with Windows Home. You will be asked for a Windows 11 Pro key during setup.")
                    : page.m.licence === "firmware" ? qsTr("This PC came with a Windows licence, so it is used. If it is for Windows Home, you will be asked for a Windows 11 Pro key during setup.")
                    : qsTr("None found on this PC. You will be asked for a Windows 11 Pro key during setup.")
            }
        }
    }
    Group {
        visible: Installer.setupPage === "win"
        heading: qsTr("Your choices")

        WCard {
            UI.ListRow {
                wrapTitle: true
                title: qsTr("Memory Windows may use")
                description: qsTr("Only while a Windows program is open")
                Choice {
                    key: "wmMem"
                    model: [4, 6, 8].filter(gb => gb <= Math.max(4, page.memory / 2)).map(gb => ({ value: gb, text: qsTr("%1 GB").arg(gb) }))
                }
            }
            UI.ListRow {
                wrapTitle: true
                title: qsTr("When to set it up")
                description: qsTr("About 35 minutes in the background. You can use the PC meanwhile")
                Choice {
                    key: "wmWhen"
                    model: [{ value: "now", text: qsTr("Straight after install") }, { value: "later", text: qsTr("I'll start it later") }]
                }
            }
        }
    }
    // Setting Windows up straight after install happens with nobody at the
    // PC, so Microsoft's terms are accepted here, with the same words as
    // Windows mode's own setup.
    WAccept {
        visible: Installer.setupPage === "win" && page.s.wmWhen === "now"
        text: qsTr("I accept Microsoft's licence terms for %1").arg("Windows 11")
        checked: !!page.s.wmTerms
        onToggled: on => page.set("wmTerms", on)
    }
    UI.LinkButton {
        visible: Installer.setupPage === "win" && page.s.wmWhen === "now"
        Layout.leftMargin: 32
        Layout.topMargin: -12
        text: qsTr("Read Microsoft's terms")
        onClicked: Installer.openLink(page.termsUrl)
    }

    // Games.
    WCard {
        visible: Installer.setupPage === "game"

        UI.ListRow {
            wrapTitle: true
            title: "Steam"
            description: qsTr("The biggest store. Most Windows games on it run here as they are.")
            Switch { key: "steam" }
        }
        UI.ListRow {
            wrapTitle: true
            title: qsTr("Epic Games and GOG")
            description: qsTr("Both in one place, through the Heroic app.")
            Switch { key: "heroic" }
        }
        UI.ListRow {
            wrapTitle: true
            title: qsTr("Online games with anti-cheat")
            description: qsTr("Some only start on a PC that can prove it hasn't been tampered with. This gets it ready for them.")
            Switch { key: "ac" }
        }
    }
    Group {
        visible: Installer.setupPage === "game" && !!page.s.ac
        heading: qsTr("Can this PC do anti-cheat?")

        WCard {
            WCheck {
                result: page.m.uefi ? "ok" : "warn"
                title: page.m.uefi ? qsTr("Started the modern way") : qsTr("Started the old way")
                description: page.m.uefi ? qsTr("This installer was started in UEFI mode.")
                                         : qsTr("Anti-cheat can never work in legacy mode. Restart the installer in UEFI mode first.")
                help: page.m.uefi ? "" : "uefi"
            }
            WCheck {
                result: page.m.secureBoot ? "ok" : "warn"
                title: qsTr("Secure Boot")
                description: page.m.secureBoot ? qsTr("Switched on.") : qsTr("Switched off. Onyz OS walks you through turning it on after the install.")
            }
            WCheck {
                result: page.m.tpm2 ? "ok" : "warn"
                title: qsTr("Security chip")
                description: page.m.tpm2 ? qsTr("This PC has a TPM 2.0 chip.") : qsTr("These games need a TPM 2.0 chip and this PC doesn't have one.")
            }
        }
    }
    UI.Note {
        visible: Installer.setupPage === "game"
        Layout.fillWidth: true
        text: qsTr("32-bit support, which Steam and many games need, is turned on for you.")
    }

    // Apps, for "Let me choose".
    WCard {
        visible: Installer.setupPage === "apps"

        Repeater {
            model: page.apps
            UI.ListRow {
                id: app
                required property var modelData
                wrapTitle: true
                title: modelData.name
                description: modelData.detail
                UI.Toggle {
                    text: ""
                    checked: (page.s.pick || {})[app.modelData.id] !== false
                    onToggled: page.setPick(app.modelData.id, checked)
                }
            }
        }
    }

    Item { Layout.fillHeight: true }

    // A heading and the card it belongs to, closer together than two blocks.
    component Group: ColumnLayout {
        property alias heading: words.text
        Layout.fillWidth: true
        spacing: 8
        WHeading { id: words }
    }
}
