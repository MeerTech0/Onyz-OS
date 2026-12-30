import QtQuick
import QtQuick.Layouts
import org.kde.prison as Prison
import WildOS.Settings
import WildOS.UI as UI

// Mobile hotspot: this PC's internet shared over Wi-Fi with phones, tablets
// and other PCs. wildos-network does the work (UI.MobileHotspot). A linked
// phone's hotspot, which the PC joins, is on Linked devices.
PageScroll {
    id: page

    readonly property bool usable: hotspot.available
    readonly property var bandNames: ({ "bg": qsTr("2.4 GHz"), "a": qsTr("5 GHz") })
    property bool showPassword: false

    UI.MobileHotspot {
        id: hotspot
        onFailed: reason => {
            if (editDialog.opened) {
                editDialog.error = qsTr("Nothing was changed. Try again.");
            } else {
                notice.show(qsTr("That didn't work"), reason, true);
            }
        }
        onSaved: editDialog.close()
        Component.onCompleted: readPassword()
    }

    Notice {
        id: notice
    }

    StatusCard {
        visible: hotspot.ready && hotspot.reason.length > 0 && !hotspot.on
        iconName: "hotspot"
        warning: true
        title: page.usable ? qsTr("The hotspot can't be turned on yet") : qsTr("This PC can't make a hotspot")
        description: hotspot.reasonText
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.usable

        Column {
            width: parent.width

            UI.SettingRow {
                minHeight: 64
                iconName: "hotspot"
                title: qsTr("Mobile hotspot")
                description: hotspot.on && hotspot.source.length > 0 && !hotspot.changing
                    ? qsTr("%1. Sharing %2.").arg(hotspot.statusText).arg(hotspot.source)
                    : hotspot.changing || hotspot.ended ? hotspot.statusText
                    : qsTr("Share this PC's internet over Wi-Fi with phones, tablets and other PCs.")
                status: hotspot.on ? qsTr("On") : qsTr("Off")

                UI.Toggle {
                    id: mainSwitch
                    anchors.verticalCenter: parent.verticalCenter
                    checked: hotspot.on
                    enabled: hotspot.on || (hotspot.reason.length === 0 && !hotspot.changing)
                    Accessible.name: qsTr("Mobile hotspot")
                    onToggled: {
                        notice.hide();
                        if (!checked) {
                            hotspot.stop();
                        } else if (hotspot.leaves.length > 0) {
                            leaveDialog.open();
                        } else {
                            hotspot.start();
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: page.usable
        spacing: 10

        SectionTitle {
            text: qsTr("Joining the hotspot")
        }

        UI.Card {
            Layout.fillWidth: true

            RowLayout {
                width: parent.width
                spacing: 0

                // The rows take their width from here, not from each other.
                Item {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: details.implicitHeight

                    Column {
                        id: details
                        width: parent.width

                        UI.SettingRow {
                            iconName: "wifi"
                            title: qsTr("Network name")
                            description: hotspot.name
                        }

                        UI.SettingRow {
                            iconName: "lock"
                            title: qsTr("Password")
                            description: page.showPassword ? hotspot.password : "••••••••••••"

                            UI.Button {
                                anchors.verticalCenter: parent.verticalCenter
                                text: page.showPassword ? qsTr("Hide") : qsTr("Show")
                                enabled: hotspot.password.length > 0
                                onClicked: page.showPassword = !page.showPassword
                            }

                            UI.Button {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Change")
                                onClicked: editDialog.open()
                            }
                        }
                    }
                }

                // Hidden with the password: it holds it.
                ColumnLayout {
                    Layout.margins: 18
                    spacing: 8
                    visible: page.showPassword && hotspot.joinCode.length > 0

                    // Cameras want dark on light and a clear edge, whatever
                    // the theme.
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: 164
                        implicitHeight: 164
                        radius: UI.Style.radiusMd
                        color: "white"

                        Prison.Barcode {
                            anchors.fill: parent
                            anchors.margins: 16
                            barcodeType: Prison.Barcode.QRCode
                            content: hotspot.joinCode
                            foregroundColor: "black"
                            backgroundColor: "white"
                            Accessible.role: Accessible.Graphic
                            Accessible.name: qsTr("QR code to join the hotspot")
                        }
                    }

                    UI.Label {
                        Layout.preferredWidth: 164
                        Layout.alignment: Qt.AlignHCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Point a phone's camera here to join")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                    }
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: page.usable
        spacing: 10

        SectionTitle {
            text: qsTr("Options")
        }

        UI.Card {
            Layout.fillWidth: true

            Column {
                width: parent.width

                UI.SettingRow {
                    // Nothing to choose with one band.
                    visible: hotspot.bands.length > 1
                    iconName: "performance"
                    title: qsTr("Band")
                    description: hotspot.follows
                        ? qsTr("The hotspot has to use the same band as the Wi-Fi network this PC is on.")
                        : qsTr("5 GHz is faster nearby. 2.4 GHz reaches further and works with every device.")

                    UI.ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: !hotspot.follows && !hotspot.changing
                        model: [{ value: "auto", text: qsTr("Any available") }].concat(hotspot.bands.map(b => ({ value: b, text: page.bandNames[b] })))
                        currentIndex: Math.max(0, model.findIndex(o => o.value === hotspot.band))
                        onActivated: hotspot.configure({ band: currentValue })
                    }
                }

                UI.SettingRow {
                    iconName: "clock"
                    title: qsTr("Turn off when no devices are connected")
                    description: qsTr("Saves power. The hotspot never turns on by itself.")

                    UI.ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        model: [
                            { value: 5, text: qsTr("After 5 minutes") },
                            { value: 15, text: qsTr("After 15 minutes") },
                            { value: 60, text: qsTr("After 1 hour") },
                            { value: 0, text: qsTr("Never") }
                        ]
                        currentIndex: model.findIndex(o => o.value === hotspot.idleMinutes)
                        onActivated: hotspot.configure({ idle: currentValue })
                    }
                }
            }
        }

        UI.Label {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            text: Firewall.enabled
                ? qsTr("Devices that join use this PC's internet, including its VPN when one is on. The firewall keeps them out of this PC's shared files and everything else on it.")
                : qsTr("Devices that join use this PC's internet, including its VPN when one is on. The firewall is off, so they can also reach anything this PC shares.")
            size: 12.5
            color: Firewall.enabled ? UI.Style.inkMuted : UI.Style.warning
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
    }

    UI.Dialog {
        id: leaveDialog
        severity: "question"
        keepInHistory: false
        title: qsTr("Disconnect from %1?").arg(hotspot.leaves)
        text: qsTr("This PC's Wi-Fi card can't stay on a network while it makes a hotspot. The PC leaves %1 while the hotspot is on and keeps using %2 for its internet. It joins %1 again when you turn the hotspot off.").arg(hotspot.leaves).arg(hotspot.source)
        // The switch goes back to what is true if this is closed.
        onClosed: mainSwitch.checked = Qt.binding(() => hotspot.on)

        buttons: [
            UI.Button {
                text: qsTr("Turn on hotspot")
                kind: "primary"
                onClicked: {
                    hotspot.start(true);
                    leaveDialog.close();
                }
            },
            UI.Button {
                text: qsTr("Cancel")
                onClicked: leaveDialog.close()
            }
        ]
    }

    UI.Dialog {
        id: editDialog

        property string error
        readonly property string problem: hotspot.nameProblem(nameField.text) || hotspot.passwordProblem(passwordField.text)

        title: qsTr("Hotspot name and password")
        text: hotspot.on ? qsTr("Devices that are connected now have to join again with the new details.") : ""
        onAboutToShow: {
            error = "";
            nameField.text = hotspot.name;
            passwordField.text = hotspot.password;
            nameField.forceActiveFocus();
            nameField.selectAll();
        }

        UI.Label {
            text: qsTr("Network name")
            size: 12.5
            color: UI.Style.inkSubtle
        }

        UI.TextField {
            id: nameField
            Layout.fillWidth: true
            Accessible.name: qsTr("Network name")
            onAccepted: saveButton.clicked()
        }

        UI.Label {
            text: qsTr("Password")
            size: 12.5
            color: UI.Style.inkSubtle
        }

        UI.TextField {
            id: passwordField
            Layout.fillWidth: true
            Accessible.name: qsTr("Password")
            onAccepted: saveButton.clicked()
            UI.SecretCopy {}
        }

        UI.Label {
            Layout.fillWidth: true
            text: editDialog.error || editDialog.problem || qsTr("Anyone with the password can use this PC's internet.")
            size: 12.5
            color: editDialog.error.length > 0 || editDialog.problem.length > 0 ? UI.Style.warning : UI.Style.inkMuted
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }

        buttons: [
            UI.Button {
                id: saveButton
                text: qsTr("Save")
                kind: "primary"
                enabled: editDialog.problem.length === 0
                onClicked: {
                    if (enabled) {
                        editDialog.error = "";
                        hotspot.configure({ name: nameField.text, password: passwordField.text });
                    }
                }
            },
            UI.Button {
                text: qsTr("Cancel")
                onClicked: editDialog.close()
            }
        ]
    }
}
