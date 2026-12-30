import QtQuick
import QtQuick.Layouts
import WildOS.Settings
import WildOS.UI as UI

// The addresses one app reached, latest first (Apps online), each with a
// button that blocks it for every app.
RecoveryDialog {
    id: dialog

    property string appId
    property bool all: false
    readonly property int shownMax: 6
    readonly property var app: AppsOnline.apps.find(a => a.id === appId) || null
    readonly property var addresses: app ? app.addresses : []
    readonly property var shown: all ? addresses : addresses.slice(0, shownMax)
    readonly property bool numbers: addresses.some(a => a.number)
    property string error

    function openFor(id) {
        appId = id;
        all = false;
        error = "";
        open();
    }

    title: app ? app.name : ""
    iconName: "globe"
    dialogWidth: 600

    Connections {
        target: AppsOnline
        function onFailed(message) {
            if (dialog.opened) {
                dialog.error = message;
            }
        }
        function onDone(what) {
            dialog.error = "";
        }
    }

    UI.Label {
        Layout.fillWidth: true
        text: qsTr("Where it has been online in the last 30 days. Blocking an address blocks it for every app.")
        size: 13
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Math.min(list.implicitHeight, 6 * 52)
        radius: 10
        color: UI.Style.tone(0.04)
        border.width: 1
        border.color: UI.Style.tone(0.07)
        clip: true

        Flickable {
            id: flick
            anchors.fill: parent
            contentHeight: list.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height

            Column {
                id: list
                width: flick.width

                Repeater {
                    model: dialog.shown

                    Item {
                        id: row
                        required property var modelData
                        required property int index
                        width: list.width
                        height: 52

                        Rectangle {
                            visible: row.index > 0
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: UI.Style.tone(0.07)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                UI.Label {
                                    Layout.fillWidth: true
                                    text: row.modelData.address
                                    size: 13
                                    elide: Text.ElideMiddle
                                }

                                UI.Label {
                                    Layout.fillWidth: true
                                    text: Format.isValid(row.modelData.last) && !(row.modelData.tried > row.modelData.last) ? Format.ago(row.modelData.last)
                                        : qsTr("Blocked") + ", " + Format.ago(row.modelData.tried)
                                    size: 12
                                    color: UI.Style.inkMuted
                                    elide: Text.ElideRight
                                }
                            }

                            UI.Button {
                                visible: !row.modelData.blocked
                                implicitHeight: 32
                                text: qsTr("Block")
                                enabled: !AppsOnline.busy
                                Accessible.name: qsTr("Block") + ", " + row.modelData.address
                                onClicked: AppsOnline.setAddressBlocked(row.modelData.address, true)
                            }

                            UI.Label {
                                visible: row.modelData.blocked
                                text: qsTr("Blocked")
                                size: 12.5
                                color: UI.Style.inkSubtle
                            }
                        }
                    }
                }
            }
        }
    }

    UI.LinkButton {
        visible: !dialog.all && dialog.addresses.length > dialog.shownMax
        text: qsTr("Show all %1").arg(dialog.addresses.length)
        onClicked: dialog.all = true
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.numbers
        text: qsTr("Some are only numbers, because the app didn't look up a name in a way that can be seen.")
        size: 12.5
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.error.length > 0
        text: dialog.error
        size: 12.5
        color: UI.Style.warning
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    buttons: UI.Button {
        implicitHeight: 32
        kind: "primary"
        text: qsTr("Close")
        onClicked: dialog.close()
    }
}
