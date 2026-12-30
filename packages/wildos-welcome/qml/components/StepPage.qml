import QtQuick
import QtQuick.Controls as C
import QtQuick.Layouts
import QtQuick.Templates as T
import QtQuick.Window
import WildOS.UI as UI

// One step of the flow, laid out as the installer's pages are (its WPage and
// footer): the heading and its line of explanation, the step's own content
// below, and the footer with a note on the left and the buttons on the
// right. A page too long for the sheet scrolls, and shows that it does.
Item {
    id: page

    property string title
    property string subtitle
    property int gap: 18
    property alias note: noteText.text
    property color noteColor: UI.Style.inkMuted
    default property alias content: body.data
    property alias buttons: buttonRow.data

    // Gives a button the keyboard without drawing its focus ring; the ring
    // appears once Tab is used, as on Windows.
    function focusQuietly(item) {
        item.forceActiveFocus(Qt.OtherFocusReason);
    }

    // Tab can reach something further down than the page shows.
    function reveal(item: Item): void {
        for (let up = item; up; up = up.parent) {
            if (up === body) {
                const y = item.mapToItem(scroller.contentItem, 0, 0).y;
                if (y - 12 < scroller.contentY)
                    scroller.contentY = Math.max(0, y - 12);
                else if (y + item.height + 12 > scroller.contentY + scroller.height)
                    scroller.contentY = Math.min(scroller.contentHeight - scroller.height, y + item.height + 12 - scroller.height);
                return;
            }
        }
    }
    Connections {
        target: page.Window.window
        function onActiveFocusItemChanged() {
            const item = page.Window.window.activeFocusItem;
            if (item && scroller.interactive)
                page.reveal(item);
        }
    }

    // What the sheet needs to show the whole step without scrolling.
    implicitHeight: 36 + body.implicitHeight + 24 + footer.height

    Flickable {
        id: scroller
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: footer.top
        contentHeight: 36 + body.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: contentHeight > height
        interactive: contentHeight > height
        T.ScrollBar.vertical: UI.ScrollBar {
            policy: scroller.interactive ? C.ScrollBar.AlwaysOn : C.ScrollBar.AsNeeded
        }

        ColumnLayout {
            id: body
            x: 40
            y: 36
            width: scroller.width - 80
            spacing: page.gap

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                UI.Label {
                    Layout.fillWidth: true
                    text: page.title
                    size: 28
                    font.weight: UI.Style.weightRegular
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    font.letterSpacing: -0.28
                    Accessible.role: Accessible.Heading
                }

                UI.Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: page.subtitle
                    size: 14
                    lineHeight: 21 * UI.Style.textScale
                    lineHeightMode: Text.FixedHeight
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: UI.Style.inkStatus
                }
            }
        }
    }

    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.max(76, Math.ceil(footerRow.implicitHeight) + 36)

        Rectangle {
            width: parent.width
            height: 1
            color: UI.Style.borderSubtle
        }

        // Windows puts the buttons bottom right with the main action last
        // in reading order, nearest the corner.
        RowLayout {
            id: footerRow
            anchors.fill: parent
            anchors.leftMargin: 40
            anchors.rightMargin: 40
            spacing: 10

            UI.Label {
                id: noteText
                Layout.fillWidth: true
                size: 13
                color: page.noteColor
                wrapMode: Text.Wrap
                maximumLineCount: 3
            }

            Row {
                id: buttonRow
                spacing: 10
            }
        }
    }
}
