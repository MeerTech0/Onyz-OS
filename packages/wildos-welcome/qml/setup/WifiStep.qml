import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import WildOS.Welcome
import WildOS.UI as UI

// Wi-Fi, through NetworkManager.
// Networks joined here belong to the computer, so the new account is online
// as soon as it signs in. A computer already online through a cable skips
// the step (Main.qml), and nothing in setup needs the internet, so Skip for
// now always works.
StepPage {
    id: page

    signal next()
    signal back()

    readonly property var wifi: FirstBoot.wifi
    readonly property bool listing: wifi.ready && wifi.available && wifi.enabled
    property string openSsid: ""
    property string failedSsid: ""
    property string failReason: ""
    property bool autoConnect: true

    title: qsTr("Connect to Wi-Fi")
    subtitle: qsTr("Onyz OS uses the internet for security updates and to finish the things you chose.")
    note: wifi.online ? "" : qsTr("You can skip this and connect later.")
    Component.onCompleted: {
        wifi.active = true;
        focusQuietly(continueButton);
    }
    Component.onDestruction: wifi.active = false

    Connections {
        target: page.wifi
        function onConnectFinished(ssid, ok, reason) {
            if (ok) {
                if (!page.autoConnect) {
                    page.wifi.setAutoConnect(ssid, false);
                }
                page.openSsid = "";
                page.failedSsid = "";
                hiddenDialog.close();
            } else {
                page.failedSsid = ssid;
                page.failReason = reason;
            }
        }
    }

    function failText() {
        if (failReason === "password") {
            return qsTr("That password didn't work. Check it and try again.");
        }
        if (failReason === "range") {
            return qsTr("This network is out of range now.");
        }
        return qsTr("Onyz OS couldn't connect to this network.");
    }

    // Where the list would be, when there is nothing to list.
    UI.Card {
        Layout.fillWidth: true
        visible: !page.listing

        UI.ListRow {
            minHeight: 62
            wrapTitle: true
            iconName: page.wifi.ready && (!page.wifi.available || !page.wifi.enabled) ? "wifi-off" : "wifi"
            title: !page.wifi.ready ? qsTr("Looking for Wi-Fi")
                : !page.wifi.available ? qsTr("This computer has no Wi-Fi")
                : qsTr("Wi-Fi is turned off")
            description: !page.wifi.ready ? qsTr("This takes a few seconds.")
                : !page.wifi.available ? qsTr("Plug in a network cable if you want to connect, or skip this for now.")
                : qsTr("Turn it on to see the networks around you.")

            UI.Button {
                visible: page.wifi.ready && page.wifi.available && !page.wifi.enabled
                text: qsTr("Turn on")
                onClicked: page.wifi.setRadio(true)
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.listing

        Column {
            width: parent.width

            UI.ListRow {
                visible: networks.count === 0
                minHeight: 52
                title: page.wifi.scanning ? qsTr("Searching for networks") : qsTr("No networks found")
            }

            Repeater {
                id: networks
                model: page.wifi.networks

                Rectangle {
                    id: entry

                    required property var modelData
                    required property int index
                    readonly property var net: modelData
                    readonly property bool open: page.openSsid === net.ssid && !net.active
                    readonly property bool needsPassword: net.secure && !net.saved && !net.enterprise

                    readonly property bool joining: page.wifi.connectingSsid === net.ssid

                    function join() {
                        page.failedSsid = "";
                        if (needsPassword) {
                            page.openSsid = net.ssid;
                        } else {
                            page.openSsid = "";
                            page.wifi.connectTo(net.ssid, "");
                        }
                    }

                    width: parent.width
                    height: row.height + (open ? form.implicitHeight + 16 : 0)
                    color: open ? UI.Style.fillSubtle(0.10, 0.08) : "transparent"

                    UI.ListRow {
                        id: row
                        divider: entry.index > 0
                        minHeight: 56
                        title: entry.net.ssid
                        description: entry.net.active ? qsTr("Connected")
                            : page.failedSsid === entry.net.ssid && !entry.open ? page.failText()
                            : entry.net.enterprise ? qsTr("Needs a work or school sign-in")
                            : entry.net.saved ? qsTr("Saved")
                            : entry.net.secure ? qsTr("Secured") : qsTr("Open")
                        descriptionColor: entry.net.active ? UI.Style.success : page.failedSsid === entry.net.ssid && !entry.open ? UI.Style.danger : UI.Style.inkMuted

                        // Four bars, 3px wide, lit up to the signal.
                        leading: Item {
                            implicitWidth: 18
                            implicitHeight: 14

                            Row {
                                anchors.bottom: parent.bottom
                                spacing: 2

                                Repeater {
                                    model: [4, 7, 10, 13]

                                    Rectangle {
                                        required property int modelData
                                        required property int index
                                        anchors.bottom: parent.bottom
                                        width: 3
                                        height: modelData
                                        radius: 1
                                        color: entry.net.signal >= index * 25 + 5 ? UI.Style.ink : UI.Style.tone(0.25)
                                    }
                                }
                            }
                        }

                        UI.Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: !!entry.net.active
                            name: "checkmark"
                            size: 18
                            strokeWidth: 2.4
                            color: UI.Style.success
                        }

                        UI.Button {
                            visible: !entry.net.active && !entry.net.enterprise && !entry.open
                            text: qsTr("Connect")
                            busy: entry.joining
                            enabled: page.wifi.connectingSsid === ""
                            Accessible.description: entry.net.ssid
                            onClicked: entry.join()
                        }
                    }

                    // Under its network, in line with its name.
                    ColumnLayout {
                        id: form
                        visible: entry.open
                        x: 18 + 31
                        y: row.height
                        width: parent.width - x - 18
                        spacing: 10
                        onVisibleChanged: if (visible) password.forceActiveFocus()

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            UI.TextField {
                                id: password
                                Layout.fillWidth: true
                                implicitHeight: 40
                                Accessible.name: placeholderText
                                Keys.onEscapePressed: page.openSsid = ""
                                revealable: true
                                UI.NoPaste {}
                                placeholderText: qsTr("Network password")
                                enabled: page.wifi.connectingSsid === ""
                                onAccepted: if (connectButton.enabled) connectButton.clicked()
                            }

                            UI.Button {
                                size: "large"
                                text: qsTr("Cancel")
                                enabled: page.wifi.connectingSsid === ""
                                onClicked: page.openSsid = ""
                            }

                            UI.Button {
                                id: connectButton
                                kind: "primary"
                                size: "large"
                                text: qsTr("Join")
                                busy: page.wifi.connectingSsid === entry.net.ssid
                                enabled: password.text.length >= 8 && page.wifi.connectingSsid === ""
                                onClicked: {
                                    page.failedSsid = "";
                                    page.wifi.connectTo(entry.net.ssid, password.text);
                                }
                            }
                        }

                        UI.Label {
                            Layout.fillWidth: true
                            visible: page.failedSsid === entry.net.ssid
                            text: page.failText()
                            size: 12
                            color: UI.Style.danger
                        }

                        UI.CheckBox {
                            text: qsTr("Connect automatically")
                            checked: page.autoConnect
                            onToggled: page.autoConnect = checked
                        }
                    }
                }
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.listing

        UI.ListRow {
            title: qsTr("Join a hidden network")

            UI.Button {
                text: qsTr("Add")
                onClicked: hiddenDialog.open()
            }
        }
    }

    UI.Note {
        Layout.fillWidth: true
        visible: !page.wifi.online || page.wifi.wiredOnline
        text: page.wifi.wiredOnline ? qsTr("You're connected with a network cable.")
            : qsTr("Using a network cable? This step is skipped when you are already online.")
    }

    // Once a network is joined, what it is, so the question doesn't come up
    // on the new desktop. Carrying on without an answer leaves it for then.
    ColumnLayout {
        id: kindQuestion

        // The network answered for stays shown with its answer.
        property var network: null
        property string chosen
        property string asking
        property bool failed: false
        readonly property var waiting: trust.unanswered
        onWaitingChanged: {
            if (waiting.uuid && (!network || waiting.uuid !== network.uuid)) {
                network = waiting;
                chosen = "";
                asking = "";
                failed = false;
            }
        }

        Layout.fillWidth: true
        visible: network !== null && page.wifi.online
        spacing: 10

        UI.NetworkTrust {
            id: trust
        }

        UI.Label {
            Layout.fillWidth: true
            text: kinds.question
            size: 15
            font.weight: UI.Style.weightSemiBold
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            Accessible.role: Accessible.Heading
        }

        UI.NetworkKinds {
            id: kinds
            Layout.fillWidth: true
            value: kindQuestion.chosen
            busy: kindQuestion.asking
            onPicked: kind => {
                kindQuestion.failed = false;
                kindQuestion.asking = kind;
                page.wifi.chooseKind(kindQuestion.network.uuid, kind);
            }
        }

        UI.Label {
            Layout.fillWidth: true
            visible: kindQuestion.failed
            text: qsTr("That couldn't be saved. Onyz OS asks again once you're signed in.")
            size: 12
            color: UI.Style.danger
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Connections {
            target: page.wifi
            function onKindFinished(kind, ok) {
                kindQuestion.asking = "";
                kindQuestion.failed = !ok;
                if (ok) {
                    kindQuestion.chosen = kind;
                }
            }
        }
    }

    // The time zone lookup on the region page needs the internet, which most
    // people only have from this page on, so it is offered again here once
    // connected, while the zone is still only the language's guess. As
    // there, it runs only when pressed.
    RowLayout {
        readonly property bool guessed: FirstBoot.zoneSource === "language" || FirstBoot.zoneSource === "installer"

        Layout.fillWidth: true
        visible: page.wifi.online && (guessed || FirstBoot.zoneSource === "internet" || FirstBoot.lookupState === "failed")
        spacing: 8

        UI.Label {
            Layout.fillWidth: true
            readonly property string zone: FirstBoot.timeZone.split("/").pop().replace(/_/g, " ")
            text: FirstBoot.lookupState === "failed" ? qsTr("The online service didn't answer. You can change the time zone in Settings.")
                : FirstBoot.zoneSource === "internet" ? qsTr("Time zone set to %1 from your internet address.").arg(zone)
                : qsTr("Time zone: %1, from your language. Finding it sends your internet address to an online service.").arg(zone)
            size: 12
            color: FirstBoot.lookupState === "failed" ? UI.Style.danger : UI.Style.inkMuted
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        UI.LinkButton {
            id: findZone

            // The region page has already set the time zone, so one found
            // from here is set as soon as it arrives.
            property bool asked: false

            visible: parent.guessed && FirstBoot.lookupState !== "failed"
            enabled: FirstBoot.lookupState !== "busy"
            text: FirstBoot.lookupState === "busy" ? qsTr("Looking it up") : qsTr("Find it for me")
            size: 12
            onClicked: {
                asked = true;
                FirstBoot.findTimeZone();
            }

            Connections {
                target: FirstBoot
                function onLookupChanged() {
                    if (findZone.asked && FirstBoot.lookupState === "done") {
                        findZone.asked = false;
                        FirstBoot.applyRegion();
                    }
                }
            }
        }
    }

    UI.Dialog {
        id: hiddenDialog
        title: qsTr("Join a hidden network")
        text: qsTr("Type the network's name exactly as it was set up on the router.")
        onOpened: hiddenName.forceActiveFocus()
        onClosed: {
            hiddenName.text = "";
            hiddenPassword.text = "";
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10

            UI.TextField {
                id: hiddenName
                Layout.fillWidth: true
                placeholderText: qsTr("Network name")
            }

            UI.TextField {
                id: hiddenPassword
                Layout.fillWidth: true
                revealable: true
                UI.NoPaste {}
                placeholderText: qsTr("Password, if it has one")
            }

            UI.Label {
                Layout.fillWidth: true
                visible: page.failedSsid.length > 0 && page.failedSsid === hiddenName.text.trim()
                text: page.failText()
                size: 12
                color: UI.Style.danger
                wrapMode: Text.WordWrap
            }
        }

        buttons: [
            UI.Button {
                kind: "primary"
                text: qsTr("Connect")
                busy: page.wifi.connectingSsid.length > 0 && page.wifi.connectingSsid === hiddenName.text.trim()
                enabled: hiddenName.text.trim().length > 0 && (hiddenPassword.text.length === 0 || hiddenPassword.text.length >= 8)
                         && page.wifi.connectingSsid === ""
                onClicked: {
                    page.failedSsid = "";
                    page.wifi.connectHidden(hiddenName.text.trim(), hiddenPassword.text);
                }
            },
            UI.Button {
                text: qsTr("Cancel")
                onClicked: hiddenDialog.close()
            }
        ]
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            onClicked: page.back()
        },
        UI.Button {
            id: continueButton
            text: page.wifi.online ? qsTr("Continue") : qsTr("Skip for now")
            kind: "primary"
            onClicked: page.next()
        }
    ]
}
