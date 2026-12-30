import QtQuick
import QtTest
import WildOS.Mail
import WildOS.UI as UI

// The day where there is no message to read, from a real calendar and task
// list rather than made-up ones.
TestCase {
    id: test
    name: "firstday"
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

    function test_day() {
        MailEngine.saveAccount({ provider: "other", email: "me@good.test", user: "me@good.test", name: "Post", fullName: "Me", imapHost: "imap.good.test", imapPort: 993,
                                 imapSecurity: "ssl", smtpHost: "smtp.good.test", smtpPort: 465, smtpSecurity: "ssl" }, "right");
        tryCompare(MailEngine.messages, "count", 3, 30000);
        wait(1500);
        MailEngine.selected = "";
        tryVerify(() => CalendarEngine.ready && CalendarEngine.calendars.length > 0, 20000);
        // Nothing on: only the date.
        compare(day.lines.length, 0);
        picture("20-day-nothing");
        const now = new Date();
        const at = (days, minutes) => new Date(now.getFullYear(), now.getMonth(), now.getDate() + days, now.getHours(), now.getMinutes() + minutes);
        CalendarEngine.saveEvent({ title: "Dentist", allDay: false, start: at(0, 30), end: at(0, 60), reminder: -1 });
        CalendarEngine.saveEvent({ title: "School closed", allDay: true, start: at(0, 0), end: at(0, 0), reminder: -1 });
        CalendarEngine.saveEvent({ title: "Next week", allDay: true, start: at(7, 0), end: at(7, 0), reminder: -1 });
        TasksEngine.addTask("Pay the rent", "all", { due: at(0, 0) });
        TasksEngine.addTask("Not yet", "all", { due: at(5, 0) });
        tryVerify(() => words("Dentist"), 20000);
        tryVerify(() => words("School closed"), 20000);
        tryVerify(() => words("Pay the rent"), 20000);
        verify(!words("Next week"));
        verify(!words("Not yet"));
        wait(300);
        picture("20-day");
        MailEngine.selectAll();
        MailEngine.archiveKeys(MailEngine.selection);
        const list = find(mail.contentItem, i => i.caughtUp !== undefined && i.dragKey !== undefined);
        tryVerify(() => list.caughtUp, 20000);
        wait(2500);
        verify(words("Dentist"));
        verify(words("Pay the rent"));
        picture("21-day-empty");
    }
}
