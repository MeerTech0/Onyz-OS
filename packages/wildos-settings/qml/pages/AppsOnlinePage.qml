import QtQuick
import QtQuick.Layouts
import WildOS.Settings
import WildOS.UI as UI

// Privacy and security > Apps online: which apps go online and where to,
// with a switch to stop each one and a list of addresses stopped for them
// all. Off until somebody turns it on. Laid out as the Firewall page is,
// which looks after the other direction. Everything goes through AppsOnline
// and its root helper, settings-apps-online.
PageScroll {
    id: page

    property bool all: false
    readonly property int shownMax: 12
    readonly property var shown: all ? AppsOnline.apps : AppsOnline.apps.slice(0, shownMax)
    readonly property bool turning: AppsOnline.busyWhat === "on" || AppsOnline.busyWhat === "off"

    readonly property string neededText: qsTr("Onyz OS needs this one, so it can't be blocked.")

    // Read from the clock, so "2 minutes ago" keeps up.
    property int minute: 0

    function whenText(app) {
        page.minute;
        if (app.needed) {
            return page.neededText;
        }
        if (app.blocked) {
            return Format.isValid(app.tried) ? qsTr("Blocked. Last tried to go online %1.").arg(Format.ago(app.tried)) : qsTr("Blocked");
        }
        if (!Format.isValid(app.last)) {
            return Format.isValid(app.tried) ? qsTr("Only tried addresses you've blocked, %1.").arg(Format.ago(app.tried)) : "";
        }
        return qsTr("Last online %1").arg(Format.ago(app.last));
    }

    function heroText() {
        if (AppsOnline.busyWhat === "on") {
            if (AppsOnline.step === "Downloading") {
                return AppsOnline.progress >= 0 ? qsTr("Downloading") + ", " + AppsOnline.progress + "%" : qsTr("Downloading");
            }
            if (AppsOnline.step === "Installing") {
                return AppsOnline.progress >= 0 ? qsTr("Installing") + ", " + AppsOnline.progress + "%" : qsTr("Installing");
            }
            return qsTr("Turning it on…");
        }
        if (AppsOnline.busyWhat === "off") {
            return qsTr("Turning it off…");
        }
        return !AppsOnline.on ? qsTr("Turn it on to see which apps go online and block the ones that shouldn't. It downloads a small free tool called OpenSnitch.")
            : !AppsOnline.watching ? qsTr("Apps go online as normal, and nothing below is blocked until it starts again. If this stays here, turn it off and on.")
            : qsTr("Every app can go online unless you block it below. Only you and an administrator can see your list.");
    }

    Component.onCompleted: AppsOnline.refresh()

    Notice {
        id: notice
        Layout.fillWidth: true
    }

    Connections {
        target: AppsOnline
        function onFailed(message) {
            notice.show(qsTr("Nothing was changed"), message, true);
        }
        function onDone(what) {
            notice.hide();
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 16

        Rectangle {
            id: hero
            readonly property bool good: AppsOnline.on && AppsOnline.watching
            Layout.fillWidth: true
            implicitHeight: heroRow.implicitHeight + 32
            radius: 12
            color: UI.Style.tone(0.05)
            border.width: 1
            border.color: UI.Style.tone(0.07)

            RowLayout {
                id: heroRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 18

                Rectangle {
                    Layout.preferredWidth: 52
                    Layout.preferredHeight: 52
                    radius: 26
                    color: hero.good ? Qt.rgba(95 / 255, 211 / 255, 141 / 255, 0.16) : AppsOnline.on ? UI.Style.warningSoft : UI.Style.tone(0.08)

                    PathIcon {
                        anchors.centerIn: parent
                        name: "globe-round"
                        size: 26
                        strokeWidth: 2.2
                        color: hero.good ? UI.Style.success : AppsOnline.on ? UI.Style.warning : UI.Style.inkMuted
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    UI.Label {
                        Layout.fillWidth: true
                        text: !AppsOnline.on ? qsTr("Apps online is off") : AppsOnline.watching ? qsTr("Apps online is on") : qsTr("Apps online isn't running")
                        size: 17
                        font.weight: UI.Style.weightBold
                        wrapMode: Text.Wrap
                    }

                    UI.Label {
                        Layout.fillWidth: true
                        text: page.heroText()
                        size: 13
                        color: UI.Style.inkMuted
                        wrapMode: Text.Wrap
                    }
                }

                UI.Toggle {
                    checked: page.turning ? AppsOnline.busyWhat === "on" : AppsOnline.on
                    enabled: AppsOnline.available && !AppsOnline.busy
                    Accessible.name: qsTr("Apps online")
                    onToggled: AppsOnline.setOn(checked)
                }
            }
        }

        RowLayout {
            visible: AppsOnline.on
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.bottomMargin: -4
            spacing: 12

            SectionTitle {
                Layout.fillWidth: true
                text: qsTr("Apps that have been online")
            }

            UI.Button {
                implicitHeight: 32
                text: qsTr("Clear the list")
                enabled: AppsOnline.watching && AppsOnline.apps.length > 0 && !AppsOnline.busy
                onClicked: AppsOnline.clear()
            }
        }

        UI.Card {
            visible: AppsOnline.on
            Layout.fillWidth: true

            Column {
                width: parent.width

                UI.SettingRow {
                    width: parent.width
                    visible: AppsOnline.apps.length === 0
                    minHeight: 60
                    title: qsTr("No app has been online yet")
                    description: qsTr("They appear here a few seconds after they connect.")
                }

                Repeater {
                    model: page.shown

                    UI.SettingRow {
                        id: appRow
                        required property var modelData
                        width: parent.width
                        minHeight: 60
                        themeIcon: modelData.icon
                        title: modelData.name
                        description: page.whenText(modelData)

                        UI.LinkButton {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: appRow.modelData.addresses.length > 0
                            text: qsTr("Details")
                            Accessible.name: qsTr("Details of %1").arg(appRow.modelData.name)
                            onClicked: details.openFor(appRow.modelData.id)
                        }

                        UI.Toggle {
                            anchors.verticalCenter: parent.verticalCenter
                            checked: !appRow.modelData.blocked
                            enabled: !AppsOnline.busy
                            locked: appRow.modelData.needed
                            lockedReason: page.neededText
                            Accessible.name: appRow.modelData.name
                            onToggled: AppsOnline.setBlocked(appRow.modelData.id, !checked)
                        }
                    }
                }

                UI.SettingRow {
                    width: parent.width
                    visible: !page.all && AppsOnline.apps.length > page.shownMax
                    title: qsTr("Show all %1").arg(AppsOnline.apps.length)
                    interactive: true
                    onClicked: page.all = true
                }
            }
        }

        RowLayout {
            visible: AppsOnline.on
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.bottomMargin: -4
            spacing: 12

            SectionTitle {
                Layout.fillWidth: true
                text: qsTr("Blocked for every app")
            }

            UI.Button {
                implicitHeight: 32
                iconName: "plus"
                text: qsTr("Block an address")
                enabled: !AppsOnline.busy
                onClicked: addressDialog.openEmpty()
            }
        }

        UI.Card {
            visible: AppsOnline.on
            Layout.fillWidth: true

            Column {
                width: parent.width

                UI.SettingRow {
                    width: parent.width
                    visible: AppsOnline.addresses.length === 0
                    title: qsTr("No addresses are blocked")
                }

                Repeater {
                    model: AppsOnline.addresses

                    UI.SettingRow {
                        id: addressRow
                        required property string modelData
                        width: parent.width
                        minHeight: 48
                        leading: PathIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "globe-round"
                            size: 20
                            strokeWidth: 1.8
                            color: UI.Style.ink
                        }
                        title: modelData

                        UI.LinkButton {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Unblock")
                            enabled: !AppsOnline.busy
                            Accessible.name: qsTr("Unblock") + ", " + addressRow.modelData
                            onClicked: AppsOnline.setAddressBlocked(addressRow.modelData, false)
                        }
                    }
                }
            }
        }

        UI.Label {
            Layout.fillWidth: true
            text: (AppsOnline.on ? qsTr("Blocks apply to everyone who uses this PC, and Onyz OS updates always get through. The list goes back 30 days. Turning this off deletes the list but remembers what you blocked.") + " " : "")
                + qsTr("Programs in Windows mode, and anything run as administrator, can't be listed or blocked here.")
            size: 12.5
            color: UI.Style.inkMuted
            wrapMode: Text.Wrap
        }
    }

    Timer {
        interval: 60000
        running: page.visible
        repeat: true
        onTriggered: page.minute += 1
    }

    AppsOnlineDialog {
        id: details
    }

    BlockAddressDialog {
        id: addressDialog
    }
}
