import QtQuick
import QtQuick.Layouts

// A line of advice under a page's controls: an icon and a sentence, with no
// card round it (the installer and the first start). `kind` is "info",
// "ok" or "warning"; `iconName` takes the place of the kind's own icon.
RowLayout {
    id: note

    property string text
    property string kind: "info"
    property string iconName: kind === "ok" ? "checkmark" : kind === "warning" ? "alert" : "info"

    spacing: 11

    Icon {
        Layout.alignment: Qt.AlignTop
        name: note.iconName
        size: 18
        color: note.kind === "ok" ? Style.success : note.kind === "warning" ? Style.warning : Style.inkMuted
    }

    Label {
        Layout.fillWidth: true
        text: note.text
        size: 13
        color: Style.inkStatus
        wrapMode: Text.Wrap
        elide: Text.ElideNone
        lineHeight: 1.35
        onLinkActivated: link => note.linkActivated(link)
    }

    signal linkActivated(string link)
}
