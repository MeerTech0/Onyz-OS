/* Disk password (notesqml@encryption). The disk password is
 * its own password, typed at every start before anything loads, so it
 * comes after the keyboard step. The answers go to global storage for the
 * partition module (wildosDiskPassword, wildosEncrypt, scrambled the way
 * Calamares scrambles passwords) and for the wildosrecovery job, which adds
 * the recovery key as a second key slot (wildosRecovery, wildosRecoveryKey).
 * Continue in the footer waits for Installer.encryptionReady.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

WPage {
    id: page

    property bool recovery: true
    property bool encrypt: true
    readonly property string pw: password.text
    readonly property bool longEnough: pw.length >= 8
    readonly property bool matching: pw !== "" && confirm.text === pw
    // 0 to 4 bars: length first, then a mix of kinds of character.
    readonly property int strength: {
        if (pw.length === 0)
            return 0;
        var kinds = [/[a-z]/, /[A-Z]/, /[0-9]/, /[^A-Za-z0-9]/].filter(function(r) { return r.test(pw); }).length;
        var score = pw.length >= 16 ? 3 : pw.length >= 12 ? 2 : pw.length >= 8 ? 1 : 0;
        return Math.min(4, score + (kinds >= 3 ? 1 : 0));
    }
    readonly property bool ready: !encrypt || (longEnough && matching)

    title: qsTr("Protect your files")
    subtitle: qsTr("Onyz OS locks its part of the disk with a password you type each time the PC starts.")

    function store() {
        Global.insert("wildosEncrypt", encrypt);
        Global.insert("wildosDiskPassword", encrypt ? Installer.obscure(pw) : "");
        Global.insert("wildosRecovery", encrypt && recovery);
        Global.insert("wildosRecoveryKey", Installer.obscure(Installer.recoveryKey));
        Installer.encryptionReady = ready;
    }
    onReadyChanged: store()
    onRecoveryChanged: store()
    onEncryptChanged: store()
    onPwChanged: store()

    function onActivate() {
        store();
        if (encrypt)
            Installer.focusItem(password.input);
    }
    function onLeave() { store(); }

    WCard {
        UI.ListRow {
            question: true
            title: qsTr("Encrypt this disk")
            description: page.encrypt ? qsTr("Recommended. Without the password, nobody can read what is on it.")
                                      : qsTr("Anyone who has this PC, or takes its disk out, can read your files.")
            UI.Toggle {
                text: ""
                checked: page.encrypt
                onToggled: page.encrypt = checked
            }
        }
    }

    RowLayout {
        visible: page.encrypt
        Layout.fillWidth: true
        spacing: 20

        WField {
            id: password
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            label: qsTr("Disk password")
            echoMode: TextInput.Password
            hint: page.pw === "" ? qsTr("Use at least 8 characters.")
                  : !page.longEnough ? qsTr("Too short")
                  //: How strong the disk password is.
                  : [qsTr("Weak", "password"), qsTr("Weak", "password"), qsTr("Fair", "password"),
                     qsTr("Good", "password"), qsTr("Strong", "password")][page.strength]

            RowLayout {
                visible: page.pw !== ""
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: 4
                        radius: 2
                        color: index >= page.strength ? UI.Style.borderControl : page.strength <= 1 ? UI.Style.warning : UI.Style.success
                    }
                }
            }
        }
        WField {
            id: confirm
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            label: qsTr("Type it again")
            echoMode: TextInput.Password
            hint: text === "" ? "" : page.matching ? qsTr("Passwords match") : qsTr("Passwords do not match yet")
        }
    }

    WCard {
        visible: page.encrypt
        UI.ListRow {
            wrapTitle: true
            title: qsTr("Create a recovery key")
            description: qsTr("A spare way in if you forget the password. You save it or write it down at the end.")
            UI.Toggle {
                text: ""
                checked: page.recovery
                onToggled: page.recovery = checked
            }
        }
    }

    UI.Note {
        Layout.fillWidth: true
        kind: page.encrypt ? "info" : "warning"
        text: page.encrypt ? page.recovery ? qsTr("If you lose both the password and the recovery key, nobody can get your files back, not even us.")
                                           : qsTr("If you lose the password, nobody can get your files back, not even us.")
                           : qsTr("You can't turn encryption on later without installing again.")
    }

    Item { Layout.fillHeight: true }
}
