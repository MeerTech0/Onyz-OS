/* A labelled WildOS.UI text field in the large size (42px, radius 10), with
 * a line underneath for a hint or an error.
 */
import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

ColumnLayout {
    id: field

    property string label: ""
    property string hint: ""
    property string error: ""
    property alias text: input.text
    // Password fields get the show and hide button; UI.TextField then owns echoMode.
    property int echoMode: TextInput.Normal
    property alias input: input
    property alias placeholder: input.placeholderText
    // Something between the field and its hint, such as a password's strength.
    default property alias extra: extraColumn.data

    spacing: 6

    WHeading {
        text: field.label
        size: 13
        Accessible.ignored: true
    }

    UI.TextField {
        id: input
        Layout.fillWidth: true
        size: "large"
        error: field.error !== ""
        revealable: field.echoMode === TextInput.Password
        UI.NoPaste { enabled: field.echoMode === TextInput.Password }
        Accessible.name: field.label
        Accessible.description: hintLabel.text
    }

    ColumnLayout {
        id: extraColumn
        Layout.fillWidth: true
        visible: children.length > 0
    }

    UI.Label {
        id: hintLabel
        Layout.fillWidth: true
        visible: text !== ""
        text: field.error !== "" ? field.error : field.hint
        size: 12
        color: field.error !== "" ? UI.Style.danger : UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
}
