import QtQuick
import QtQuick.Layouts
import WildOS.Files
import WildOS.UI as UI

// What a network drive is called on this PC, as File Explorer lets one be
// renamed. The shared folder keeps its own name, and leaving this empty gives
// the drive its first name back.
UI.Dialog {
    id: dialog

    property string udi

    title: qsTr("Rename")

    function show(drive, name) {
        udi = drive;
        nameBox.text = name;
        open();
        nameBox.forceActiveFocus();
        nameBox.selectAll();
    }

    function accept() {
        close();
        FileOps.renameNetworkDrive(udi, nameBox.text);
    }

    UI.Label {
        Layout.fillWidth: true
        text: qsTr("Name")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: nameBox
        Layout.fillWidth: true
        maximumLength: 64
        Accessible.name: qsTr("Name")
        Keys.onReturnPressed: dialog.accept()
        Keys.onEnterPressed: dialog.accept()
    }

    buttons: [
        UI.Button {
            text: qsTr("Cancel")
            onClicked: dialog.close()
        },
        UI.Button {
            text: qsTr("OK")
            kind: "primary"
            onClicked: dialog.accept()
        }
    ]
}
