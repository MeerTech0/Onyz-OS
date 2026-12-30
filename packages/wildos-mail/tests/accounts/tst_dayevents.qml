import QtQuick
import QtTest
import WildOS.Mail
import WildOS.UI as UI

// What else is on that day, beside an event being made and on an invitation:
// that day's events and not its neighbours', in whatever time zone TZ says.
TestCase {
    id: test
    name: "dayevents"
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

    Component {
        id: invitation
        InvitationCard {
            width: 900
            myEmail: "me@good.test"
        }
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

    readonly property date base: { const n = new Date(); return new Date(n.getFullYear(), n.getMonth(), n.getDate() + 3); }
    function at(days, hours, minutes) {
        return new Date(base.getFullYear(), base.getMonth(), base.getDate() + days, hours, minutes);
    }
    function titles(events) {
        return events.map(e => e.title).sort().join(",");
    }
    function test_1events() {
        tryVerify(() => CalendarEngine.ready && CalendarEngine.calendars.length > 0, 20000);
        wait(2500);
        // The first and last half hours are where a slip of a zone shows.
        for (const [day, name] of [[-1, "Before"], [0, "Same"], [1, "After"]]) {
            CalendarEngine.saveEvent({ title: name + " early", allDay: false, start: at(day, 0, 10), end: at(day, 0, 40), reminder: -1 });
            CalendarEngine.saveEvent({ title: name + " noon", allDay: false, start: at(day, 12, 0), end: at(day, 13, 0), reminder: -1 });
            CalendarEngine.saveEvent({ title: name + " late", allDay: false, start: at(day, 23, 10), end: at(day, 23, 40), reminder: -1 });
        }
        wait(1500);
    }
    function test_2editor_data() {
        return [{ tag: "00:15", h: 0, m: 15 }, { tag: "12:30", h: 12, m: 30 }, { tag: "23:15", h: 23, m: 15 }];
    }
    function test_2editor(data) {
        mail.section = "calendar";
        let editor = null;
        tryVerify(() => editor = find(mail.contentItem, i => i.shownDay !== undefined && i.dayEvents !== undefined), 10000);
        editor.dayEvents = [];
        editor.shownDay = at(20, 0, 0);
        wait(300);
        compare(titles(editor.dayEvents), "");
        editor.parent.visible = true;
        for (let i = editor; i && i !== mail.contentItem; i = i.parent) {
            if (i.editing !== undefined && i !== editor) {
                i.editing = true;
            }
        }
        editor.start(null, { title: "New", start: at(0, data.h, data.m) });
        tryCompare(editor, "visible", true);
        tryVerify(() => titles(editor.dayEvents) === "Same early,Same late,Same noon", 5000, titles(editor.dayEvents));
        if (data.h === 12) {
            wait(500);
            verify(words("Same noon"));
            verify(!words("Before noon"));
            verify(!words("After noon"));
            picture("22-editor");
        }
        editor.shownDay = at(1, 0, 0);
        tryVerify(() => titles(editor.dayEvents) === "After early,After late,After noon", 5000, titles(editor.dayEvents));
        editor.shownDay = at(-1, 0, 0);
        tryVerify(() => titles(editor.dayEvents) === "Before early,Before late,Before noon", 5000, titles(editor.dayEvents));
    }
    function utc(d) {
        return d.toISOString().replace(/[-:]|\.\d+/g, "");
    }
    function test_3invitation_data() {
        return test_2editor_data();
    }
    function test_3invitation(data) {
        const start = at(0, data.h, data.m);
        const ics = ["BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//test//EN", "METHOD:REQUEST", "BEGIN:VEVENT", "UID:invite" + data.h, "DTSTAMP:" + utc(new Date()),
                     "DTSTART:" + utc(start), "DTEND:" + utc(new Date(start.getTime() + 1200000)), "SUMMARY:Invited", "ORGANIZER:mailto:ann@good.test",
                     "ATTENDEE;PARTSTAT=NEEDS-ACTION:mailto:me@good.test", "END:VEVENT", "END:VCALENDAR", ""].join("\r\n");
        const card = invitation.createObject(mail.contentItem, { ics: ics });
        verify(card.visible);
        tryVerify(() => titles(card.dayEvents) === "Same early,Same late,Same noon", 5000, titles(card.dayEvents));
        if (data.h === 12) {
            wait(300);
            verify(find(card, i => i.text === "Same noon" && shown(i)));
            verify(find(card, i => i.text === "Overlaps Same noon" && shown(i)));
            picture("23-invitation");
        }
        // Another screen asking for a neighbouring day doesn't change it.
        CalendarEngine.loadDay(at(-1, 0, 0));
        CalendarEngine.loadDay(at(1, 0, 0));
        wait(600);
        compare(titles(card.dayEvents), "Same early,Same late,Same noon");
        card.destroy();
    }
}
