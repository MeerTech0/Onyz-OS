import QtQuick
import QtQuick.Layouts
import WildOS.Mail
import WildOS.UI as UI
import "Formats.js" as Formats

// Today at a glance where there is no message to read: the date, what is
// next in the calendar and the tasks due today. With neither, just the date.
// Each line comes to rest a little after the one above it.
Item {
    id: block

    // White words over a picture, or the pane's own ink.
    property bool onPicture: false
    // The room there is; lines that don't fit are left out.
    property real roomFor: 1000
    readonly property color ink: onPicture ? "#ffffff" : UI.Style.ink
    readonly property color inkMuted: onPicture ? Qt.rgba(1, 1, 1, 0.82) : UI.Style.inkMuted

    property date now: new Date()
    readonly property int dayNumber: Math.floor(Date.UTC(now.getFullYear(), now.getMonth(), now.getDate()) / 86400000)
    property var today: []
    property var tomorrow: []

    function load() {
        if (!visible) {
            return;
        }
        now = new Date();
        // The calendar only says when something changes in the days it was
        // asked for. Its page asks too, but a while after Mail has opened.
        if (isNaN(CalendarEngine.rangeStart.getTime())) {
            CalendarEngine.setRange(now, new Date(now.getFullYear(), now.getMonth(), now.getDate() + 2));
        }
        CalendarEngine.loadDay(now);
        CalendarEngine.loadDay(new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1));
    }
    onVisibleChanged: load()
    Component.onCompleted: load()
    Connections {
        target: CalendarEngine
        enabled: block.visible
        function onDayLoaded(day, events) {
            // A plain date arrives as midnight UTC, which is still the day
            // before in the Americas.
            const number = Math.floor(day.getTime() / 86400000);
            if (number === block.dayNumber) {
                block.today = events;
            } else if (number === block.dayNumber + 1) {
                block.tomorrow = events;
            }
        }
        function onEventsChanged() {
            soon.restart();
        }
        function onReadyChanged() {
            soon.restart();
        }
    }
    // A sync changes events many at a time.
    Timer {
        id: soon
        interval: 300
        onTriggered: block.load()
    }
    // Events drop off as they end, and midnight brings the next day.
    Timer {
        interval: 60000
        repeat: true
        running: block.visible
        onTriggered: {
            const before = block.dayNumber;
            block.now = new Date();
            // With its page left on another month, nothing says so when
            // today changes.
            const watched = CalendarEngine.rangeStart.getTime() / 86400000 <= block.dayNumber && block.dayNumber < CalendarEngine.rangeEnd.getTime() / 86400000;
            if (block.dayNumber !== before || !watched) {
                block.load();
            }
        }
    }

    // [{when, title, open}]: today's events still to come or under way, or
    // tomorrow's once today has none left, then today's tasks.
    readonly property var lines: {
        const out = [];
        const left = today.filter(e => new Date(e.end) > now);
        for (const e of left.slice(0, 3)) {
            out.push({ when: e.allDay ? qsTr("All day") : e.timeText, title: e.title });
        }
        if (left.length === 0) {
            for (const e of tomorrow.slice(0, 2)) {
                out.push({ when: e.allDay ? qsTr("Tomorrow") : qsTr("Tomorrow, %1").arg(e.timeText), title: e.title });
            }
        }
        const due = TasksEngine.revision >= 0 ? TasksEngine.tasks("planned", "", false, "due").filter(t => t.dueState === "today") : [];
        for (const t of due.slice(0, 3)) {
            out.push({ when: qsTr("Due today"), title: t.title });
        }
        return out.slice(0, Math.max(0, Math.floor((roomFor - heading.implicitHeight - 20) / UI.Style.px(28))));
    }

    // 0 to 1 as it comes in.
    function arrive(wait) {
        coming.to = 0;
        coming.jump(0);
        if (wait > 0 && !UI.Style.reducedMotion) {
            later.interval = wait;
            later.restart();
        } else {
            coming.to = 1;
        }
    }
    Timer {
        id: later
        onTriggered: coming.to = 1
    }
    UI.Spring {
        id: coming
        motion: UI.Style.springArrive
        to: 1
    }
    readonly property real arrived: coming.value

    implicitWidth: column.implicitWidth
    implicitHeight: column.implicitHeight
    Accessible.role: Accessible.StaticText
    Accessible.name: [heading.text.replace("\n", " ")].concat(lines.map(l => l.when + " " + l.title)).join(", ")

    ColumnLayout {
        id: column
        width: parent.width
        spacing: 0

        UI.Label {
            id: heading
            Layout.fillWidth: true
            Layout.bottomMargin: block.lines.length > 0 ? 14 : 0
            text: Formats.names().toString(block.now, "dddd") + "\n" + Formats.dayAndMonth(block.now)
            // Every line starts at the same side, whatever it is written in.
            horizontalAlignment: Text.AlignLeft
            size: 34
            font.weight: UI.Style.weightSemiBold
            color: block.ink
            wrapMode: Text.WordWrap
            opacity: UI.Style.clamp01(block.arrived)
            transform: Translate {
                y: (1 - block.arrived) * 16
            }
        }
        Repeater {
            model: block.lines
            delegate: RowLayout {
                id: line
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Layout.preferredHeight: UI.Style.px(28)
                spacing: 10
                opacity: UI.Style.clamp01(block.arrived)
                transform: Translate {
                    y: (1 - block.arrived) * (27 + line.index * 11)
                }

                UI.Label {
                    text: line.modelData.when
                    size: 14
                    font.weight: UI.Style.weightSemiBold
                    color: block.ink
                }
                UI.Label {
                    Layout.fillWidth: true
                    text: line.modelData.title
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignLeft
                    size: 14
                    color: block.inkMuted
                    elide: Text.ElideRight
                }
            }
        }
    }
}
