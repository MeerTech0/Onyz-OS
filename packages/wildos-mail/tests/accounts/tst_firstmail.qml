import QtQuick
import QtTest
import WildOS.Mail
import WildOS.UI as UI

// The whole window from no account at all: the question on the first page,
// every way on from it, the first mail coming in, the day where there is no
// message, and swiping one away.
TestCase {
    id: test
    name: "firstmail"
    when: windowShown
    width: 100
    height: 100
    visible: true

    property var mail: null
    property var setup: null
    readonly property string tag: (UI.Style.reducedMotion ? "still-" : "") + (UI.Style.dark ? "dark" : "light")
    Component {
        id: whole
        Main {}
    }

    function find(item, wanted) {
        if (!item) {
            return null;
        }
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
    function all(item, wanted, out) {
        if (wanted(item)) {
            out.push(item);
        }
        for (const child of item.children || []) {
            all(child, wanted, out);
        }
        return out;
    }
    function shown(item) {
        for (let i = item; i; i = i.parent) {
            if (!i.visible || i.opacity < 0.05) {
                return false;
            }
        }
        return true;
    }
    function picture(name) {
        let done = false;
        mail.contentItem.grabToImage(r => {
            r.saveToFile("/out/" + test.tag + "-" + name + ".png");
            done = true;
        });
        tryVerify(() => done);
    }
    function button(words) {
        return find(mail.contentItem, i => i.text === words && i.clicked !== undefined && shown(i));
    }
    function words(part) {
        return find(mail.contentItem, i => typeof i.text === "string" && i.text.includes(part) && shown(i));
    }
    function type(text) {
        for (const c of text) {
            keyClick(c);
        }
    }
    function clear() {
        keyClick(Qt.Key_A, Qt.ControlModifier);
        keyClick(Qt.Key_Delete);
    }
    function rows() {
        return all(mail.contentItem, i => i.swipeOut !== undefined && i.key && shown(i) && i.enabled && i.parent.parent.parent, [])
            .filter(i => MailEngine.messages.indexOf(i.key) >= 0).sort((a, b) => a.y - b.y);
    }
    readonly property var day: find(mail ? mail.contentItem : null, i => i.roomFor !== undefined)

    function initTestCase() {
        mail = whole.createObject(test);
        mail.width = 1280;
        mail.height = 760;
        mail.requestActivate();
        tryVerify(() => mail.active);
        setup = find(mail.contentItem, i => i.faced !== undefined);
        verify(setup);
    }

    // In another language: how its words fit.
    readonly property bool foreign: !/^(C|en)/.test(Qt.locale().uiLanguages[0] || "C")
    function test_0foreign() {
        if (!foreign) {
            skip("English");
        }
        const from = Qt.locale().uiLanguages[0] + "-";
        wait(1000);
        picture(from + "1");
        for (const [address, step] of [["dan@some-firm.co", "email"], ["dan@icloud.com", "password"], ["dan@outlook.com", "microsoft"], ["dan@gmail.com", "google"]]) {
            setup.open();
            type(address);
            wait(700);
            picture(from + "2-" + step + "-typed");
            if (step !== "email") {
                keyClick(Qt.Key_Return);
                tryCompare(setup, "step", step);
                if (step === "password") {
                    type("abc");
                }
                wait(700);
                picture(from + "3-" + step);
            }
        }
        mail.width = 520;
        wait(300);
        picture(from + "4-small");
        mail.width = 1280;
        MailEngine.saveAccount(good, "right");
        tryCompare(MailEngine.messages, "count", 3, 30000);
        wait(1500);
        MailEngine.selected = "";
        day.today = [{ end: new Date(Date.now() + 9e6), allDay: false, timeText: "10:30", title: "Team catch-up" }, { end: new Date(Date.now() + 9e6), allDay: true, timeText: "", title: "School closed" }];
        wait(300);
        picture(from + "5-nothing");
        MailEngine.selectAll();
        MailEngine.archiveKeys(MailEngine.selection);
        wait(2500);
        picture(from + "6-empty");
    }
    readonly property var good: ({ provider: "other", email: "me@good.test", user: "me@good.test", name: "Post", fullName: "Me", imapHost: "imap.good.test", imapPort: 993,
                                   imapSecurity: "ssl", smtpHost: "smtp.good.test", smtpPort: 465, smtpSecurity: "ssl" })
    function init() {
        if (foreign && qtest_results.functionName !== "test_0foreign") {
            skip("English words only");
        }
    }

    function test_1question() {
        verify(setup.visible && setup.first && setup.faced);
        compare(setup.step, "email");
        wait(1200);
        picture("1-question");
        // Ready to type into without a click.
        type("someone");
        verify(!button("Continue"), "nothing to press yet");
        for (const [address, says] of [["dan@gmail.com", "Sign in with Google"], ["dan@hotmail.co.uk", "Sign in with Microsoft"],
                                       ["dan@icloud.com", "Continue"], ["dan@yahoo.com", "Continue"], ["dan@aol.com", "Continue"], ["dan@fastmail.com", "Continue"]]) {
            clear();
            type(address);
            tryVerify(() => button(says) !== null, 3000, address);
            verify(!words("Who provides"), address);
        }
        wait(600);
        picture("2-typed");
        clear();
        type("dan@some-firm.co");
        tryVerify(() => button("Continue"));
        verify(words("Who provides"));
        wait(600);
        picture("3-unknown");
        // A tile by keyboard.
        for (let i = 0; i < 12 && setup.picked.length === 0; ++i) {
            keyClick(Qt.Key_Tab);
            const at = mail.activeFocusItem;
            if (at && at.modelData && at.modelData.id === "gmail") {
                keyClick(Qt.Key_Space);
            }
        }
        compare(setup.picked, "gmail");
        tryVerify(() => button("Sign in with Google"));
    }
    function test_2providers() {
        for (const [address, step, says] of [["dan@icloud.com", "password", "iCloud Mail needs an app password"], ["dan@fastmail.com", "password", "Fastmail needs an app password"],
                                             ["dan@yahoo.com", "password", "Yahoo Mail needs an app password"], ["dan@aol.com", "password", "AOL Mail needs an app password"]]) {
            setup.open();
            type(address);
            keyClick(Qt.Key_Return);
            tryCompare(setup, "step", step);
            tryVerify(() => words(says), 3000, says);
            wait(500);
            picture("4-" + address.split("@")[1].split(".")[0]);
            // The password box has the keyboard.
            type("abc");
            tryVerify(() => button("Sign in"));
            const back = button("Back");
            verify(back);
            mouseClick(back);
            compare(setup.step, "email");
        }
        setup.open();
        type("dan@proton.me");
        keyClick(Qt.Key_Return);
        tryVerify(() => words("Proton Mail Bridge"));
        wait(500);
        picture("5-proton");
        for (const [address, step] of [["dan@gmail.com", "google"], ["dan@outlook.com", "microsoft"]]) {
            setup.open();
            type(address);
            keyClick(Qt.Key_Return);
            tryCompare(setup, "step", step);
            wait(500);
            picture("6-" + step);
            verify(button("Open the page again") || words("Open the page again"));
            mouseClick(button("Back"));
            compare(setup.step, "email");
        }
    }
    function test_3manual() {
        setup.open();
        type("me@good.test");
        setup.choose("other");
        compare(setup.step, "manual");
        wait(500);
        picture("7-manual");
        const form = find(mail.contentItem, i => i.useIncoming !== undefined);
        form.fill({ imapHost: "imap.good.test", imapPort: 9999, imapSecurity: "ssl", smtpHost: "smtp.good.test", smtpPort: 465, smtpSecurity: "ssl", user: "me@good.test" });
        form.password = "right";
        setup.proceed();
        tryVerify(() => setup.error.includes("refused"), 30000);
        picture("8-refused");
    }
    // The container has no way out, so iCloud's server can't be found.
    function test_3offline() {
        setup.open();
        type("dan@icloud.com");
        keyClick(Qt.Key_Return);
        tryCompare(setup, "step", "password");
        type("abc");
        keyClick(Qt.Key_Return);
        tryVerify(() => setup.error.length > 0, 60000);
        console.info("offline says", setup.error);
        compare(setup.step, "password");
        verify(setup.opened);
        wait(500);
        picture("8-offline");
    }
    function test_4mail() {
        setup.open();
        type("me@good.test");
        setup.settings = good;
        setup.askPassword();
        tryVerify(() => words("And your password?"));
        type("wrong");
        keyClick(Qt.Key_Return);
        tryVerify(() => setup.error.length > 0, 30000);
        wait(400);
        picture("9-wrong");
        clear();
        type("right");
        const back = find(mail.contentItem, i => i.stage === undefined && i.opening !== undefined && i.parent === setup);
        keyClick(Qt.Key_Return);
        tryVerify(() => MailEngine.hasAccounts, 30000);
        const start = Date.now();
        const seen = [];
        const came = [];
        for (let i = 0; i < 40 && setup.first; ++i) {
            const w = back.opening.width;
            seen.push(Math.round(Date.now() - start) + ":" + Math.round(back.opening.x) + "," + Math.round(back.opening.y) + " " + Math.round(w) + "x" + Math.round(back.opening.height) + " o" + back.opacity.toFixed(2));
            if (i === 8) {
                picture("10-drawback");
            }
            came.push(rows().map(r => r.drop.toFixed(0)).join("/"));
            wait(30);
        }
        console.info("draw back", seen.join(" | "));
        tryCompare(setup, "first", false);
        verify(!setup.visible);
        tryCompare(MailEngine.messages, "count", 3, 30000);
        console.info("rows", came.join(" "));
        tryVerify(() => rows().length === 3 && rows().every(r => Math.abs(r.drop) < 0.1));
        wait(500);
        MailEngine.selected = "";
        verify(day.visible);
        day.today = [{ end: new Date(Date.now() + 9e6), allDay: false, timeText: "10:30", title: "Team catch-up" }];
        wait(300);
        picture("11-nothing");
        day.today = [];
        wait(100);
        picture("12-dateonly");
    }
    function test_5swipe() {
        MailEngine.messages.filter = "all";
        tryCompare(MailEngine.messages, "count", 3);
        let row = rows()[1];
        const key = row.key;
        const x = row.width - 40;
        const y = row.height / 2;
        const drag = () => find(mail.contentItem, i => i.dragKey !== undefined).dragKey;
        // Up and down is never a swipe.
        mousePress(row, x, y);
        for (let i = 1; i < 8; ++i) {
            mouseMove(row, x - i, y + i * 6, 10);
        }
        compare(row.aside, 0);
        verify(drag().length > 0, "a drag to a folder");
        mouseRelease(row, x - 8, y + 48);
        compare(drag(), "");
        // A short one goes back.
        mousePress(row, x, y);
        for (let i = 1; i < 9; ++i) {
            mouseMove(row, x - i * 8, y, 20);
        }
        verify(row.swiping);
        compare(Math.round(row.aside), -64);
        compare(drag(), "");
        wait(200);
        mouseRelease(row, x - 64, y);
        tryVerify(() => Math.abs(row.aside) < 0.1);
        compare(MailEngine.messages.count, 3);
        // Off the edge towards the folders it is a drag to one of them.
        mousePress(row, x, y);
        for (let i = 1; i < 12; ++i) {
            mouseMove(row, x - i * (x + 30) / 11, y, 20);
        }
        verify(!row.swiping);
        compare(drag(), key);
        mouseRelease(row, x, y);
        tryVerify(() => Math.abs(row.aside) < 0.1);
        compare(MailEngine.messages.count, 3);
        // A finger going down is left to the list; one going across swipes.
        wait(600);
        row = rows()[1];
        compare(row.aside, 0);
        const touch = touchEvent(row);
        touch.press(1, row, x, y).commit();
        for (let i = 1; i < 10; ++i) {
            touch.move(1, row, x - i, y + i * 6).commit();
            wait(15);
        }
        compare(drag(), "");
        compare(row.aside, 0);
        touch.release(1, row, x - 9, y + 54).commit();
        wait(400);
        row = rows()[1];
        touch.press(1, row, x, y).commit();
        for (let i = 1; i < 8; ++i) {
            touch.move(1, row, x - i * 9, y).commit();
            wait(15);
        }
        verify(row.swiping, "a finger swipes");
        wait(200);
        touch.release(1, row, x - 63, y).commit();
        tryVerify(() => Math.abs(row.aside) < 0.1);
        compare(MailEngine.messages.count, 3);
        // Far enough archives, at once.
        row = rows()[1];
        mousePress(row, x, y);
        for (let i = 1; i < 11; ++i) {
            mouseMove(row, x - i * 18, y, 20);
        }
        picture("13-swipe");
        wait(200);
        mouseRelease(row, x - 180, y);
        compare(MailEngine.messages.count, 2);
        verify(MailEngine.messages.indexOf(key) < 0);
        wait(90);
        picture("14-going");
        wait(700);
        const bar = button("Undo");
        verify(bar);
        picture("15-undo");
        mouseClick(bar);
        tryVerify(() => MailEngine.messages.count === 3 && rows().length === 3, 20000);
        const path = [];
        for (let i = 0; i < 8; ++i) {
            path.push(Math.round(Math.min(...rows().map(r => r.aside))));
            wait(30);
        }
        console.info("back", path.join(" "));
        tryVerify(() => rows().every(r => Math.abs(r.aside) < 0.1));
        verify(UI.Style.reducedMotion || Math.min(...path) < -20, "slides back in");
    }
    function test_6empty() {
        MailEngine.selectAll();
        MailEngine.archiveKeys(MailEngine.selection);
        const list = find(mail.contentItem, i => i.caughtUp !== undefined && i.dragKey !== undefined);
        tryVerify(() => list.caughtUp, 20000);
        wait(120);
        picture("16-empty-in");
        wait(1800);
        picture("17-empty");
        verify(words("You're all caught up"));
        day.today = [{ end: new Date(Date.now() + 9e6), allDay: false, timeText: "10:30", title: "Team catch-up" }, { end: new Date(Date.now() + 9e6), allDay: true, timeText: "", title: "School closed" }];
        wait(200);
        picture("18-empty-events");
        mail.width = 520;
        wait(300);
        picture("19-small");
        mail.width = 1280;
    }
}
