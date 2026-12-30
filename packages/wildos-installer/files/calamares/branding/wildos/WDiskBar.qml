/* The disk as it will be: what the other system keeps, then Onyz OS. */
import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

RowLayout {
    id: bar

    property string otherName: ""
    property string otherSize: ""
    // How much of the disk the other system keeps, 0 for none of it.
    property real otherShare: 0
    property string wildosSize: ""

    Layout.fillWidth: true
    // Its parts fill it, which would make it fill the page.
    Layout.fillHeight: false
    Layout.preferredHeight: 40
    spacing: 3

    component Part: Rectangle {
        id: part
        property string name
        property string size
        property color ink: UI.Style.ink
        property bool strong: false

        Layout.fillHeight: true

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 10

            UI.Label {
                Layout.fillWidth: true
                text: part.name
                size: 13
                color: part.ink
                font.weight: part.strong ? UI.Style.weightMedium : UI.Style.weightRegular
            }
            UI.Label {
                visible: part.width > 150
                text: part.size
                size: 13
                color: part.ink
                font.weight: part.strong ? UI.Style.weightMedium : UI.Style.weightRegular
            }
        }
    }

    Part {
        visible: bar.otherShare > 0
        Layout.preferredWidth: (bar.width - bar.spacing) * bar.otherShare
        color: UI.Style.borderControl
        topLeftRadius: 12
        bottomLeftRadius: 12
        topRightRadius: 6
        bottomRightRadius: 6
        name: bar.otherName
        size: bar.otherSize
    }
    Part {
        Layout.fillWidth: true
        color: UI.Style.accent
        topLeftRadius: bar.otherShare > 0 ? 6 : 12
        bottomLeftRadius: bar.otherShare > 0 ? 6 : 12
        topRightRadius: 12
        bottomRightRadius: 12
        name: "Onyz OS"
        size: bar.wildosSize
        ink: UI.Style.textOnAccent
        strong: true
    }
}
