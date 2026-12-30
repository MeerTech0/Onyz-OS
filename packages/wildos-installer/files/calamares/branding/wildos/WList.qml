/* A list to pick one thing from, with a search box over it: languages and
 * keyboard layouts. The page gives it rows as [{ label, detail }] and says
 * which is picked; picking one emits picked(index).
 *
 * The arrow keys pick as they move, as in a set of radio buttons. A page
 * whose picks take a moment waits for the last of them (see keyboardq.qml).
 */
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import WildOS.Installer
import WildOS.UI as UI

ColumnLayout {
    id: control

    property string title: ""
    property string placeholder: ""
    property string emptyText: ""
    property alias query: search.text
    readonly property alias count: list.count
    signal picked(int index)

    // Takes the place of the rows and keeps the list where it was, so
    // picking one never makes it jump.
    function show(rows: var, index: int): void {
        const y = list.contentY;
        list.model = rows;
        list.currentIndex = index;
        list.forceLayout();
        list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height));
        if (index >= 0)
            list.positionViewAtIndex(index, ListView.Contain);
    }
    function reveal(index: int): void {
        list.forceLayout();
        if (index >= 0)
            list.positionViewAtIndex(index, ListView.Center);
    }
    function focusSearch(): void {
        Installer.focusItem(search);
    }

    spacing: 8

    WHeading {
        text: control.title
    }

    UI.SearchField {
        id: search
        Layout.fillWidth: true
        placeholderText: control.placeholder
        Accessible.name: control.placeholder
        // Enter takes the first one found.
        onAccepted: if (text.length > 0 && list.count > 0) control.picked(0)
        Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 156
        radius: UI.Style.radiusMd
        color: UI.Style.surfaceRaised
        border.width: 1
        border.color: UI.Style.borderSubtle

        UI.Label {
            anchors.centerIn: parent
            width: parent.width - 48
            visible: list.count === 0
            text: control.emptyText
            size: 13
            color: UI.Style.inkMuted
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }

        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            highlightFollowsCurrentItem: false
            keyNavigationEnabled: false
            activeFocusOnTab: true
            currentIndex: -1
            Accessible.role: Accessible.List
            Accessible.name: control.title
            T.ScrollBar.vertical: UI.ScrollBar {
                policy: list.contentHeight > list.height ? T.ScrollBar.AlwaysOn : T.ScrollBar.AsNeeded
            }

            // A plain item does not say how it got the keyboard.
            property bool byMouse: false
            onActiveFocusChanged: if (!activeFocus) byMouse = false

            function move(to: int): void {
                if (count === 0)
                    return;
                byMouse = false;
                const next = Math.max(0, Math.min(count - 1, to));
                if (next === currentIndex)
                    return;
                currentIndex = next;
                positionViewAtIndex(next, ListView.Contain);
                control.picked(next);
            }
            Keys.onUpPressed: move(currentIndex - 1)
            Keys.onDownPressed: move(currentIndex + 1)
            Keys.onPressed: event => {
                const page = Math.max(1, Math.floor(height / 36) - 1);
                if (event.key === Qt.Key_PageDown)
                    move(currentIndex + page);
                else if (event.key === Qt.Key_PageUp)
                    move(currentIndex - page);
                else if (event.key === Qt.Key_Home)
                    move(0);
                else if (event.key === Qt.Key_End)
                    move(count - 1);
                else
                    return;
                event.accepted = true;
            }

            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool selected: ListView.isCurrentItem

                width: ListView.view.width - (list.contentHeight > list.height ? 10 : 0)
                // Layout names differ at the end, so a long one is never cut.
                height: Math.max(36, name.implicitHeight + 14)
                radius: UI.Style.radiusSm
                color: selected ? UI.Style.accent : hover.hovered ? UI.Style.surfaceHover : "transparent"
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.detail ? modelData.label + ", " + modelData.detail : modelData.label
                Accessible.checkable: true
                Accessible.checked: selected

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: row.modelData.indent ? 26 : 12
                    anchors.rightMargin: 12
                    spacing: 10

                    UI.Label {
                        id: name
                        Layout.fillWidth: true
                        text: row.modelData.label
                        size: 14
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        // Arabic would otherwise sit at the far end of its row.
                        horizontalAlignment: Text.AlignLeft
                        font.weight: row.selected ? UI.Style.weightMedium : UI.Style.weightRegular
                        color: row.selected ? UI.Style.textOnAccent : UI.Style.ink
                    }
                    UI.Label {
                        visible: text !== ""
                        Layout.maximumWidth: row.width / 2
                        text: row.modelData.detail || ""
                        size: 12
                        color: row.selected ? UI.Style.textOnAccent : UI.Style.inkMuted
                    }
                }

                HoverHandler {
                    id: hover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: {
                        list.byMouse = true;
                        list.forceActiveFocus(Qt.MouseFocusReason);
                        control.picked(row.index);
                    }
                }
            }
        }

        UI.FocusRing {
            targetRadius: parent.radius
            visible: list.activeFocus && !list.byMouse
        }
    }
}
