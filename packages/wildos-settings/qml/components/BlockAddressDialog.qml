import QtQuick
import QtQuick.Layouts
import WildOS.Settings
import WildOS.UI as UI

// Block an address for every app (Apps online). A pasted web address is
// taken as its site.
RecoveryDialog {
    id: dialog

    property string error
    readonly property string address: AppsOnline.toAddress(field.text)

    function openEmpty() {
        field.text = "";
        error = "";
        open();
        field.forceActiveFocus();
    }

    function submit() {
        if (address.length > 0 && !AppsOnline.busy) {
            error = "";
            AppsOnline.setAddressBlocked(address, true);
        }
    }

    title: qsTr("Block an address")
    iconName: "globe"
    dialogWidth: 480

    Connections {
        target: AppsOnline
        function onDone(what) {
            if (dialog.opened) {
                dialog.close();
            }
        }
        function onFailed(message) {
            if (dialog.opened) {
                dialog.error = message;
            }
        }
    }

    UI.Label {
        Layout.fillWidth: true
        text: qsTr("No app will be able to reach it, or anything under it. Blocking example.com also blocks news.example.com.")
        size: 13
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.TextField {
        id: field
        Layout.fillWidth: true
        accessibleName: qsTr("Address")
        placeholderText: "example.com"
        onAccepted: dialog.submit()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: dialog.error.length > 0 ? dialog.error
            : field.text.trim().length > 3 && dialog.address.length === 0 ? qsTr("That isn't an address yet. It looks like example.com or 203.0.113.7.")
            : dialog.address.length > 0 && dialog.address !== field.text.trim().toLowerCase() ? qsTr("This blocks %1.").arg(dialog.address) : ""
        size: 12.5
        color: dialog.error.length > 0 ? UI.Style.warning : UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    buttons: [
        UI.Button {
            implicitHeight: 32
            text: qsTr("Cancel")
            onClicked: dialog.close()
        },
        UI.Button {
            implicitHeight: 32
            kind: "primary"
            text: qsTr("Block")
            enabled: dialog.address.length > 0 && !AppsOnline.busy
            onClicked: dialog.submit()
        }
    ]
}
