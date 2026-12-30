/* A box to tick beside a sentence that is being agreed to. The sentence
 * ticks it too, as a label does.
 */
import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

RowLayout {
    id: accept

    property string text: ""
    property bool checked: false
    signal toggled(bool on)

    Layout.fillWidth: true
    spacing: 16

    UI.CheckBox {
        id: box
        Layout.alignment: Qt.AlignTop
        checked: accept.checked
        Accessible.name: accept.text
        onToggled: {
            accept.toggled(checked);
            checked = Qt.binding(() => accept.checked);
        }
    }
    UI.Label {
        Layout.fillWidth: true
        Layout.topMargin: 4
        text: accept.text
        wrapMode: Text.Wrap
        elide: Text.ElideNone
        Accessible.ignored: true

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: accept.toggled(!accept.checked)
        }
    }
}
