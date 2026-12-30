/* Page scaffold shared by the installer's QML pages: a title, a line of
 * explanation and the page's own content below. Calamares pads the page area
 * (see stylesheet.qss), so the page starts at its top-left corner. The page
 * itself is transparent: the glass sheet behind it shows through.
 *
 * Some languages need half as much room again as English, so a page that
 * no longer fits scrolls instead of running off the sheet.
 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import WildOS.UI as UI

Item {
    id: page

    property string title: ""
    property string subtitle: ""
    // The space between the page's blocks, which the artboards vary by page.
    property int gap: 18
    default property alias content: body.data
    readonly property int inset: 4
    // A short column in the middle of the page instead of the whole of it.
    property bool centred: false

    // How much of the page is out of sight.
    readonly property real overflow: Math.max(0, view.contentHeight - view.height)

    function toEnd(): void {
        view.contentY = overflow;
    }
    function toTop(): void {
        view.contentY = 0;
    }
    // Tab can reach something further down than the page shows.
    function reveal(item: Item): void {
        for (let up = item; up; up = up.parent) {
            if (up === column) {
                const y = item.mapToItem(column, 0, 0).y;
                if (y - 12 < view.contentY)
                    view.contentY = Math.max(0, y - 12);
                else if (y + item.height + 12 > view.contentY + view.height)
                    view.contentY = Math.min(view.contentHeight - view.height, y + item.height + 12 - view.height);
                return;
            }
        }
    }
    Connections {
        target: page.Window.window
        function onActiveFocusItemChanged() {
            const item = page.Window.window.activeFocusItem;
            if (item && view.interactive)
                page.reveal(item);
        }
    }

    TextMetrics {
        id: ink
        font: heading.font
        text: page.title
    }

    Flickable {
        id: view
        anchors.fill: parent
        // The page is cut off at its top edge, and the letters of some
        // scripts, Tamil among them, rise above the line they are on.
        anchors.topMargin: Math.max(0, Math.ceil(-ink.tightBoundingRect.y - heading.baselineOffset))
        contentWidth: width
        contentHeight: column.height
        interactive: contentHeight > height
        clip: interactive
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: UI.ScrollBar {
            policy: view.interactive ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
        }

        ColumnLayout {
            id: column
            // Room for focus rings at the edges, and for the bar to have a
            // strip of its own beside the cards.
            x: page.centred ? Math.round((view.width - width) / 2) : page.inset
            y: page.centred ? Math.max(0, Math.round((view.height - height) / 2)) : 0
            width: Math.min(page.centred ? 560 : 10000, view.width - 2 * page.inset - (view.interactive ? 10 : 0))
            height: page.centred ? implicitHeight : Math.max(implicitHeight, view.height)
            spacing: page.gap

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                UI.Label {
                    id: heading
                    Layout.fillWidth: true
                    text: page.title
                    size: 28
                    font.weight: UI.Style.weightRegular
                    font.letterSpacing: -0.28
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    Accessible.role: Accessible.Heading
                }
                UI.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.subtitle
                    color: UI.Style.inkStatus
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 21
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
            }

            ColumnLayout {
                id: body
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: page.gap
            }
        }
    }
}
