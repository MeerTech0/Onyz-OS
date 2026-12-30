import QtQuick
import QtQuick.Layouts
import WildOS.Mail
import WildOS.UI as UI

// One message in the list (MailMicrosoft.dc): the sender's initials, name,
// subject and time, and a line of preview, each on its own fixed line as
// Outlook sets them. Unread mail is bold with an accent bar at the left
// edge and its subject in the accent, as Outlook marks it.
Item {
    id: row

    required property int index
    required property string key
    required property string from
    required property string fromAddress
    required property string initials
    required property int avatar
    required property string subject
    required property string preview
    required property string time
    required property bool unread
    required property bool flagged
    required property bool pinned
    required property bool attachment
    required property bool draft
    // A reply set aside under this message shows it as a draft, as Outlook
    // marks a conversation with an unsent reply.
    readonly property bool replyWaiting: ParkedReplies.keys.indexOf(key) >= 0
    required property string folderName
    required property int threadCount
    // Conversations: 1 for a message listed under its conversation's row,
    // whether that row is open, and whether the message is from Sent.
    required property int threadLevel
    required property bool threadOpen
    required property bool otherFolder
    required property var categories
    required property bool isSelected
    required property bool muted

    property bool showFolder: false
    property string highlight
    // The list has the keyboard: the selection shows in full, with its
    // accent pill, and goes quieter when the keyboard is elsewhere.
    property bool listActive: false
    // Moved with the keyboard rather than clicked, so the current row
    // shows its focus outline.
    property bool keyboardFocus: false
    // Being dragged to a folder, with the other messages going with it.
    property bool dragged: false

    signal selected(string key)
    signal threadToggled(string key)
    signal menuRequested(string key, real x, real y)
    signal openRequested(string key)
    // A drag from this row started, moved (in the row's own coordinates)
    // or ended; the list draws what follows the pointer.
    signal dragStarted(string key)
    signal dragMoved(real x, real y)
    signal dragEnded()
    // Given a message to show, whether made for it or used again.
    signal fresh()
    // Swiped aside far enough to archive, let go at this speed.
    signal swiped(string key, real from, real speed)

    // A swipe towards the start of the row, where the folders are too: left,
    // or right in a language that reads that way.
    readonly property int swipeWay: LayoutMirroring.enabled ? 1 : -1
    readonly property alias swiping: mouse.swiping
    // How far the row has been swiped, below 0 for the way that archives.
    readonly property real aside: swipe.value
    readonly property real shift: -swipeWay * aside
    readonly property bool canSwipe: !draft
    // Archived rows slide out this far, and come back from there on Undo.
    readonly property real swipeOut: -width
    // since: how many seconds of it have been seen already.
    function comeBack(since) {
        const w = 2 * Math.PI / UI.Style.springReturn.response;
        const left = Math.exp(-w * since);
        swipe.jump(swipeOut * left * (1 + w * since));
        swipe.motion = Qt.binding(() => UI.Style.springReturn);
        swipe.to = 0;
        swipe.velocity = -swipeOut * w * w * since * left;
    }
    function settle() {
        swipe.motion = Qt.binding(() => UI.Style.springSwipeBack);
        swipe.to = 0;
        swipe.letGo();
    }
    UI.Spring {
        id: swipe
        epsilon: 0.05
        motion: UI.Style.springSwipeBack
    }

    // Coming in as mail arrives for the first time, after the rows above it.
    function arrive(wait) {
        if (UI.Style.reducedMotion) {
            return;
        }
        coming.jump(0);
        comingLater.interval = Math.max(1, wait);
        comingLater.restart();
    }
    UI.Spring {
        id: coming
        motion: UI.Style.springItem
        to: 1
    }
    Timer {
        id: comingLater
        onTriggered: coming.to = 1
    }
    readonly property real drop: (coming.value - 1) * 26

    readonly property bool current: isSelected
    readonly property bool hovered: rowHover.hovered || actions.hovered
    readonly property bool compact: MailPrefs.density === "compact"
    readonly property real gap: MailPrefs.density === "roomy" ? 12 : compact ? 4 : 8
    readonly property real textScale: MailPrefs.textScale
    readonly property real lineBox: UI.Style.px(20 * textScale)
    // Conversations leave a column for the chevron; their messages sit
    // under the row's text, without a picture of their own.
    readonly property bool threaded: MailEngine.messages.conversations
    readonly property bool nested: threadLevel > 0

    // Each quick action Settings can choose, as Outlook names them.
    readonly property var actionKinds: ({
        archive: { icon: "archive", tip: qsTr("Archive"), run: () => MailEngine.archiveKeys([row.key]) },
        delete: { icon: "trash", tip: qsTr("Delete"), run: () => MailEngine.removeKeys([row.key]) },
        flag: { icon: "flag", tip: row.flagged ? qsTr("Clear flag") : qsTr("Flag"), run: () => MailEngine.setFlaggedKeys([row.key], !row.flagged) },
        read: { icon: "read-unread", tip: row.unread ? qsTr("Mark as read") : qsTr("Mark as unread"), run: () => MailEngine.setReadKeys([row.key], row.unread) },
        pin: { icon: "pin", tip: row.pinned ? qsTr("Unpin") : qsTr("Pin"), run: () => MailEngine.togglePin(row.key) }
    })

    // Wraps each match in the search in bold (MailMsSearch.dc).
    function marked(text) {
        const plain = text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        if (highlight.length === 0) {
            return plain;
        }
        const escaped = highlight.replace(/[.*+?^${}()|[\]\\]/g, "\\$&").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        return plain.replace(new RegExp("(" + escaped + ")", "ig"), "<b>$1</b>");
    }

    // The preview line of a search result with the words found marked, as
    // the search board marks them.
    function markedPreview(text) {
        const plain = text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        const escaped = highlight.replace(/[.*+?^${}()|[\]\\]/g, "\\$&").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        const mark = UI.Style.dark ? "#5c4a12" : "#ffe9a8";
        return "<span style=\"white-space:pre\">" + plain.replace(new RegExp("(" + escaped + ")", "ig"),
            "<span style=\"background-color:" + mark + "; color:" + UI.Style.ink + "\">$1</span>") + "</span>";
    }

    // The selected row's delegate may be given to another message while the
    // list scrolls, where its pill would be seen fading away.
    ListView.onReused: {
        pill.hideNow();
        mouse.swiping = false;
        comingLater.stop();
        coming.jump(1);
        swipe.jump(0);
        row.fresh();
    }
    Component.onCompleted: row.fresh()

    implicitHeight: content.implicitHeight + row.gap * 2
    Accessible.role: Accessible.ListItem
    Accessible.name: unread ? qsTr("Unread, %1, %2, %3").arg(from).arg(subject).arg(time) : qsTr("%1, %2, %3").arg(from).arg(subject).arg(time)
    Accessible.description: muted ? qsTr("Muted") : ""
    Accessible.selected: current

    // What a swipe uncovers.
    Loader {
        active: row.aside < -0.5
        anchors.fill: parent
        sourceComponent: SwipeBacking {
            uncovered: -row.aside
            way: row.swipeWay
        }
    }

    Rectangle {
        transform: Translate {
            x: row.shift
            y: row.drop
        }
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        // Keeps highlighted neighbours apart.
        anchors.bottomMargin: 1
        radius: UI.Style.radiusXs
        opacity: content.opacity
        // Hover is neutral and always fainter than the selection, which
        // carries the accent while the list has the keyboard (Outlook's
        // brand-tinted selection) and a neutral fill when it doesn't. The
        // hover fades in and clears at once, so moving along the list never
        // lights two rows. It comes before the colour so it sees the change
        // in hover first.
        Behavior on color {
            enabled: rowHover.hovered && !row.current
            ColorAnimation { duration: UI.Style.rowHoverDuration }
        }
        readonly property color hoverFill: MailStyle.paneHover
        color: row.current ? (row.listActive ? UI.Style.accentAlpha(0.20, 0.12) : UI.Style.surfaceSelected)
            : rowHover.hovered ? hoverFill : Qt.alpha(hoverFill, 0)

        Rectangle {
            visible: row.unread && !(row.current && row.listActive)
            x: 0
            y: 8
            width: 3
            height: parent.height - 16
            radius: 2
            color: UI.Style.accent
        }
        UI.SelectionPill {
            id: pill
            anchors.verticalCenter: parent.verticalCenter
            current: row.current && row.listActive
            group: "messages"
        }
        UI.FocusRing {
            visible: row.keyboardFocus && row.listActive && MailEngine.selected === row.key
            anchors.margins: 0
            targetRadius: UI.Style.radiusXs - 4
        }
    }

    // What a dragged message carries to a folder: every selected message
    // if it is one of them, otherwise just itself.
    Item {
        id: dragProxy
        width: 1
        height: 1
        property bool dragging: false
        Drag.active: dragging
        Drag.keys: ["wildos-mail-messages"]
        Drag.mimeData: ({ "text/plain": row.subject })
        Drag.hotSpot.x: 0
        Drag.hotSpot.y: 0
        property var keys: []
    }

    // A label cut short takes the pointer from the area below for its tooltip.
    HoverHandler {
        id: rowHover
        enabled: mouse.enabled
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // Without this the list takes the pointer to scroll, and a message
        // can't be dragged to a folder.
        // A finger is left to the list until it has clearly gone sideways.
        preventStealing: !byTouch || swiping
        property bool byTouch: false
        property point pressedAt
        property bool swiping: false

        // A clear, level pull starts a swipe. The folders are that way too,
        // so it turns into a drag to a folder once the pointer leaves the
        // row for them.
        function swipeTo(event) {
            const along = (event.x - pressedAt.x) * row.swipeWay;
            const across = Math.abs(event.y - pressedAt.y);
            if (!swiping && !dragProxy.dragging && along > 6 && along > across * 2) {
                swiping = row.canSwipe && MailEngine.selection.length < 2;
            }
            if (!swiping) {
                return false;
            }
            const past = row.swipeWay < 0 ? -event.x : event.x - row.width;
            if (!byTouch && (past > 8 || Math.abs(event.y - row.height / 2) > row.height)) {
                swiping = false;
                row.settle();
                return false;
            }
            swipe.drag(along >= 0 ? -along : UI.Style.stretch(-along, 40));
            return true;
        }
        function endSwipe(cancelled) {
            if (!swiping) {
                return;
            }
            swiping = false;
            const from = swipe.value;
            swipe.letGo();
            const speed = swipe.velocity;
            if (!cancelled && from + speed * 0.2 < -150) {
                row.swiped(row.key, from, speed);
            } else {
                row.settle();
            }
        }
        // Outlook selects on the press, not the release. A press on a row
        // already in a multiple selection keeps the selection, so it can
        // be dragged; the click then narrows it to this row.
        onPressed: function (event) {
            pressedAt = Qt.point(event.x, event.y);
            byTouch = event.source !== Qt.MouseEventNotSynthesized;
            if (event.button === Qt.RightButton) {
                if (!row.isSelected) {
                    row.selected(row.key);
                }
            } else if (event.modifiers & Qt.ControlModifier) {
                MailEngine.toggleSelect(row.key);
            } else if (event.modifiers & Qt.ShiftModifier) {
                MailEngine.extendSelect(row.key);
            } else if (!row.isSelected) {
                row.selected(row.key);
            }
        }
        // The dragged point follows the pointer exactly, so the folder under
        // the pointer is the one that takes the drop.
        onPositionChanged: function (event) {
            if (!pressed || !(pressedButtons & Qt.LeftButton)) {
                return;
            }
            if (swipeTo(event)) {
                return;
            }
            // A finger going up or down scrolls.
            if (byTouch && !dragProxy.dragging && Math.abs(event.y - pressedAt.y) >= Math.abs(event.x - pressedAt.x)) {
                return;
            }
            dragProxy.x = event.x;
            dragProxy.y = event.y;
            // Room to tell a level pull from the start of a drag.
            if (!dragProxy.dragging && Math.abs(event.x - pressedAt.x) + Math.abs(event.y - pressedAt.y) > 10) {
                dragProxy.keys = row.isSelected ? MailEngine.selection : [row.key];
                dragProxy.dragging = true;
                row.dragStarted(row.key);
            }
            if (dragProxy.dragging) {
                row.dragMoved(event.x, event.y);
            }
        }
        onReleased: {
            endSwipe(false);
            if (dragProxy.dragging) {
                dragProxy.Drag.drop();
                dragProxy.dragging = false;
                row.dragEnded();
            }
        }
        onCanceled: {
            endSwipe(true);
            if (dragProxy.dragging) {
                dragProxy.dragging = false;
                row.dragEnded();
            }
        }
        onClicked: function (event) {
            if (dragProxy.dragging) {
                return;
            }
            if (event.button === Qt.RightButton) {
                row.menuRequested(row.key, event.x, event.y);
            } else if (!(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) && MailEngine.selection.length > 1) {
                row.selected(row.key);
            }
        }
        onDoubleClicked: function (event) {
            if (event.button === Qt.LeftButton) {
                row.openRequested(row.key);
            }
        }
    }

    // Outlook's quick actions while the pointer is over the message: plain
    // icons on the first line, where the pin, clip and flag step aside for
    // them, so the time stays in view.
    Row {
        id: actions
        transform: Translate {
            x: row.shift
        }
        property bool hovered: hoverActions.hovered
        visible: row.hovered && !row.draft && !row.swiping
        z: 2
        anchors.right: content.right
        anchors.rightMargin: -6
        y: content.y + senderLine.y + Math.round((senderLine.height - height) / 2)
        spacing: 0

        HoverHandler {
            id: hoverActions
        }
        Repeater {
            model: (MailPrefs.quickActions || []).filter(kind => row.actionKinds[kind] !== undefined).slice(0, 4)
            delegate: CommandButton {
                required property string modelData
                iconOnly: true
                iconSize: 16
                iconName: row.actionKinds[modelData].icon
                tip: row.actionKinds[modelData].tip
                implicitWidth: 28
                implicitHeight: 28
                onClicked: row.actionKinds[modelData].run()
            }
        }
    }

    // Opens and closes the conversation, as Outlook's chevron does.
    MouseArea {
        id: chevron
        visible: row.threadCount > 1
        z: 2
        x: 10
        y: content.y + senderLine.y + Math.round((senderLine.height - height) / 2)
        width: 22
        height: 22
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        transform: [
            UI.Press { pressed: chevron.pressed },
            Translate {
                x: row.shift
                y: row.drop
            }
        ]
        opacity: content.arrived
        Accessible.role: Accessible.Button
        Accessible.name: row.threadOpen ? qsTr("Collapse conversation") : qsTr("Expand conversation")
        onClicked: row.threadToggled(row.key)

        Rectangle {
            anchors.fill: parent
            radius: UI.Style.radiusXs
            color: chevron.pressed ? UI.Style.surfacePressed : chevron.containsMouse ? MailStyle.paneHover : "transparent"
        }
        MailIcon {
            anchors.centerIn: parent
            name: "chevron-right"
            size: 14
            color: UI.Style.inkMuted
            rotation: row.threadOpen ? 90 : 0
            Behavior on rotation {
                NumberAnimation {
                    duration: UI.Style.motionFast
                    easing: UI.Style.easeOut
                }
            }
        }
    }

    RowLayout {
        id: content
        // Dimmed while it is being dragged. Not the row itself, whose
        // opacity the list's add transition animates.
        readonly property real arrived: UI.Style.clamp01(coming.value * 1.4)
        opacity: (row.dragged ? 0.5 : 1) * arrived
        transform: Translate {
            x: row.shift
            y: row.drop
        }
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: row.nested ? 34 + 32 + 11 : row.threaded ? 34 : 20
        anchors.rightMargin: 18
        anchors.topMargin: row.gap
        spacing: 11

        SenderBadge {
            visible: !row.nested
            Layout.alignment: Qt.AlignTop
            initials: row.initials
            colourIndex: row.avatar
            image: !row.nested && SenderImages.revision >= 0 ? SenderImages.imageFor(row.fromAddress) : ""
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            RowLayout {
                id: senderLine
                Layout.fillWidth: true
                spacing: 6

                UI.Label {
                    Layout.fillWidth: true
                    text: row.draft || row.replyWaiting ? qsTr("[Draft] ") + row.from : row.from
                    size: 14 * row.textScale
                    lineHeightMode: Text.FixedHeight
                    lineHeight: row.lineBox
                    verticalAlignment: Text.AlignVCenter
                    font.weight: row.unread ? UI.Style.weightBold : UI.Style.weightRegular
                    color: row.draft || row.replyWaiting ? UI.Style.danger : UI.Style.ink
                    elide: Text.ElideRight
                }
                UI.Label {
                    visible: row.showFolder || row.otherFolder
                    text: row.folderName
                    size: 12
                    color: UI.Style.inkMuted
                }
                UI.Label {
                    visible: row.threadCount > 1 && !row.threadOpen
                    text: row.threadCount
                    size: 11.5
                    color: UI.Style.inkMuted
                }
                MailIcon {
                    visible: row.muted && !actions.visible
                    name: "bell-off"
                    size: 14
                    color: UI.Style.inkMuted
                }
                MailIcon {
                    visible: row.pinned && !actions.visible
                    name: "pin"
                    size: 14
                    color: UI.Style.inkMuted
                }
                MailIcon {
                    visible: row.attachment && !actions.visible
                    name: "paperclip"
                    size: 14
                    color: UI.Style.inkMuted
                }
                MailIcon {
                    visible: row.flagged && !actions.visible
                    name: "flag"
                    size: 14
                    color: UI.Style.danger
                }
                // Keeps the sender's name clear of the quick actions drawn
                // over the line's end, without making the line taller.
                Item {
                    visible: actions.visible
                    implicitWidth: actions.width - 6
                    implicitHeight: 0
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                UI.Label {
                    Layout.fillWidth: true
                    // A conversation's messages share its subject, so each
                    // shows its first words instead.
                    text: row.nested ? row.marked(row.preview) : row.marked(row.subject)
                    textFormat: Text.StyledText
                    size: 14 * row.textScale
                    lineHeightMode: Text.FixedHeight
                    lineHeight: row.lineBox
                    verticalAlignment: Text.AlignVCenter
                    font.weight: row.unread ? UI.Style.weightBold : UI.Style.weightRegular
                    // Outlook's unread subject is in the brand colour; on
                    // the accent-tinted selection it goes back to ink so it
                    // keeps its contrast.
                    color: row.unread && !(row.current && row.listActive) ? UI.Style.accentText : UI.Style.ink
                    elide: Text.ElideRight
                }
                UI.Label {
                    text: row.time
                    size: 12 * row.textScale
                    lineHeightMode: Text.FixedHeight
                    lineHeight: row.lineBox
                    verticalAlignment: Text.AlignVCenter
                    color: UI.Style.inkMuted
                }
            }

            UI.Label {
                id: previewLabel
                Layout.fillWidth: true
                visible: text.length > 0 && !row.compact && !row.nested
                readonly property bool marking: row.highlight.length > 0 && row.preview.toLowerCase().indexOf(row.highlight.toLowerCase()) >= 0
                // Rich text can't elide, so the snippet is cut to the line's
                // width as plain text first and then marked, which keeps the
                // ellipsis of every other row.
                text: marking ? row.markedPreview(previewFit.elidedText) : row.preview
                textFormat: marking ? Text.RichText : Text.PlainText
                size: 12.5 * row.textScale
                lineHeightMode: Text.FixedHeight
                lineHeight: UI.Style.px(18 * row.textScale)
                verticalAlignment: Text.AlignVCenter
                color: UI.Style.inkMuted
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                maximumLineCount: 1

                TextMetrics {
                    id: previewFit
                    font: previewLabel.font
                    text: row.preview
                    elide: Text.ElideRight
                    elideWidth: previewLabel.width
                }
            }

            CategoryTags {
                Layout.fillWidth: true
                Layout.topMargin: 4
                model: row.categories
                textSize: 11.5 * row.textScale
            }
        }
    }
}
