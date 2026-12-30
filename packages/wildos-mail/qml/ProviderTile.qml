import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

// A compact tile per provider, two to a row, chosen with a click or Space
// and confirmed with Continue (or a double-click, or Enter).
Rectangle {
    id: tile

    required property var modelData
    property bool chosen: false
    signal picked()
    signal confirmed()

    implicitHeight: 54
    radius: UI.Style.radiusSm
    // Fades in on hover and clears at once, so moving along a list
    // never lights two items. It comes before the colour so it sees
    // the change in hover first.
    Behavior on color {
        enabled: tileHover.hovered
        ColorAnimation { duration: UI.Style.hoverDuration }
    }
    color: chosen ? UI.Style.surfaceSelected : tileHover.hovered ? UI.Style.surfaceHover : UI.Style.surfaceRaised
    border.width: chosen ? 2 : 1
    border.color: chosen ? UI.Style.accent : UI.Style.borderSubtle
    activeFocusOnTab: true
    Keys.onSpacePressed: picked()
    Keys.onReturnPressed: {
        picked();
        confirmed();
    }
    Keys.onEnterPressed: {
        picked();
        confirmed();
    }
    Accessible.role: Accessible.RadioButton
    Accessible.name: modelData.name
    Accessible.checked: chosen
    Accessible.onPressAction: picked()

    UI.FocusRing {
        visible: tile.activeFocus
        targetRadius: tile.radius
    }
    // A label cut short takes the pointer from the area below for its tooltip.
    HoverHandler {
        id: tileHover
        enabled: tileMouse.enabled
    }
    MouseArea {
        id: tileMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: tile.picked()
        onDoubleClicked: {
            tile.picked();
            tile.confirmed();
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 10
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        spacing: 1
        UI.Label {
            Layout.fillWidth: true
            text: tile.modelData.name
            size: 13
            font.weight: UI.Style.weightSemiBold
            elide: Text.ElideRight
        }
        UI.Label {
            Layout.fillWidth: true
            text: tile.modelData.note
            size: 11.5
            color: UI.Style.inkMuted
            elide: Text.ElideRight
        }
    }
}
