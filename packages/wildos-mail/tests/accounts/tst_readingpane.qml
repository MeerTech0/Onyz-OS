import QtCore
import QtQuick
import QtTest
import WildOS.Mail

// Where the reading pane goes, picked from the ribbon and from Settings: each
// pick is kept, saved, and still there when the window is opened again.
TestCase {
    id: test
    name: "readingpane"
    when: windowShown
    width: 100
    height: 100
    visible: true

    property var mail: null
    Component {
        id: whole
        Main {}
    }
    Component {
        id: saved
        Settings {
            category: "Window"
            property string readingPane: "unset"
        }
    }

    function find(item, wanted) {
        if (wanted(item)) {
            return item;
        }
        for (const child of item.children || []) {
            const found = find(child, wanted);
            if (found) {
                return found;
            }
        }
        return null;
    }
    function shown(item) {
        for (let i = item; i; i = i.parent) {
            if (!i.visible) {
                return false;
            }
        }
        return true;
    }
    function button(words) {
        return find(mail.contentItem, i => typeof i.text === "string" && i.text.startsWith(words) && i.clicked !== undefined && shown(i));
    }
    function open() {
        mail = whole.createObject(test);
        mail.width = 1280;
        mail.height = 800;
        mail.visible = true;
        wait(1500);
    }
    function close() {
        mail.destroy();
        mail = null;
        wait(800);
    }
    function onDisk() {
        const s = saved.createObject(test);
        const value = s.readingPane;
        s.destroy();
        return value;
    }
    function viewTab() {
        const tab = find(mail.contentItem, i => i.modelData !== undefined && i.modelData !== null && i.modelData.id === "view" && i.active !== undefined);
        verify(tab);
        mouseClick(tab);
        tryVerify(() => button("Reading pane: ") !== null);
    }

    function test_1account() {
        MailEngine.saveAccount({
            email: "me@good.test", user: "me@good.test", provider: "other", fullName: "Me", name: "Post",
            imapHost: "imap.good.test", imapPort: 993, imapSecurity: "ssl",
            smtpHost: "smtp.good.test", smtpPort: 465, smtpSecurity: "ssl"
        }, "right");
        tryCompare(MailEngine.messages, "count", 3, 30000);
    }
    function test_2ribbonGoesRound() {
        open();
        viewTab();
        const seen = [button("Reading pane: ").text];
        for (let i = 0; i < 3; i++) {
            mouseClick(button("Reading pane: "));
            wait(300);
            seen.push(button("Reading pane: ").text);
        }
        compare(seen.join(", "), "Reading pane: on the right, Reading pane: on the bottom, Reading pane: off, Reading pane: on the right");
    }
    function test_3settingsAreKept() {
        mail.showSettings = true;
        const page = find(mail.contentItem, i => i.shownSections !== undefined);
        verify(page);
        page.section = "mail";
        tryVerify(() => button("Hide") !== null);
        wait(900); // the page has risen into place
        mouseClick(button("Hide"));
        tryVerify(() => onDisk() === "off");
        mail.showSettings = false;
        tryVerify(() => button("Reading pane: ") !== null);
        compare(button("Reading pane: ").text, "Reading pane: off");
    }
    function test_4stillThereNextTime() {
        close();
        open();
        viewTab();
        compare(button("Reading pane: ").text, "Reading pane: off");
        mouseClick(button("Reading pane: "));
        compare(button("Reading pane: ").text, "Reading pane: on the right");
        close();
    }
    // What the fault left behind on PCs that had it.
    function test_5mendsWhatWasSaved() {
        const s = saved.createObject(test);
        s.readingPane = "ReadingPane_QMLTYPE_1(0x1)";
        s.sync();
        s.destroy();
        wait(300);
        open();
        viewTab();
        mouseClick(button("Reading pane: "));
        compare(button("Reading pane: ").text, "Reading pane: on the bottom");
        close();
    }
}
