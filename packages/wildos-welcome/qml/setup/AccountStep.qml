import QtQuick
import QtQuick.Layouts
import WildOS.Welcome
import WildOS.UI as UI

// Your account. It is made by the setup service as soon as Continue is
// pressed; the steps after are then chosen for it. Coming back and changing
// something makes it again.
//
// On an encrypted PC one password does everything unless that is switched
// off: the disk password, typed once and checked against the disk by the
// service. Otherwise there are two fields for a password of its own, and
// "Continue without a password" is the quiet way round them: a link, then a
// warning whose main button goes back to them.
StepPage {
    id: page

    signal next()
    signal back()

    // What was here when the page was left, except passwords.
    property var draft: ({})
    signal drafted(var values)

    readonly property bool working: FirstBoot.state === "creating"
    readonly property bool failed: FirstBoot.state === "failed"

    // Their first letter. Settings changes it to a photo later.
    readonly property string picture: FirstBoot.initialPicture(FirstBoot.initialOf(nameField.text), UI.Style.accents[0].colour, UI.Style.fontFamily)

    readonly property bool onePassword: FirstBoot.encrypted && onePasswordSwitch.checked
    // Continue was pressed before the disk had answered.
    property bool waiting: false

    // What the account was last made with, so Back then Continue does not
    // make it again for nothing.
    property string madeWith: ""
    readonly property string choices: choicesWith(onePassword ? diskField.text : passwordField.text, onePassword ? "" : hintField.text)
    function choicesWith(password, hint) {
        return JSON.stringify([nameField.text, computerField.text, onePassword, password, diskSignIn.checked, hint]);
    }
    // What the account being made was asked for with.
    property string making: ""

    readonly property bool nameOk: nameField.text.trim().length > 0 && !/[:,=\\]/.test(nameField.text)
    readonly property bool computerOk: FirstBoot.validComputerName(computerField.text)
    readonly property bool mismatch: confirmField.text.length > 0 && confirmField.text !== passwordField.text
    readonly property bool hintBad: hintField.text.length > 0 && passwordField.text.length > 0 && hintField.text.indexOf(passwordField.text) >= 0
    readonly property bool ready: nameOk && computerOk && (onePassword ? FirstBoot.diskCheck === "right"
        : passwordField.text.length > 0 && confirmField.text === passwordField.text && !hintBad)

    title: qsTr("Create your account")
    subtitle: qsTr("It lives on this PC only. Onyz OS never asks you to sign in online.")
    note: failed ? FirstBoot.error
        : working ? qsTr("Creating your account.")
        : !onePassword && hintBad ? qsTr("The hint can't contain the password itself.")
        : qsTr("You can add your own photo later in Settings, under Accounts.")
    noteColor: failed || (!onePassword && hintBad) ? UI.Style.danger : UI.Style.inkMuted
    Component.onCompleted: nameField.forceActiveFocus()
    Component.onDestruction: {
        drafted({ name: nameField.text, computer: computerField.text, onePassword: onePasswordSwitch.checked });
        FirstBoot.checkDiskPassword("");
    }

    Connections {
        target: FirstBoot
        function onAccountCreated() {
            page.madeWith = page.making;
            page.next();
        }
        function onDiskCheckChanged() {
            if (page.waiting && FirstBoot.diskCheck !== "checking") {
                page.waiting = false;
                // After the bindings: "ready" has not heard the answer yet.
                Qt.callLater(page.submit);
            }
        }
    }

    function submit() {
        if (working) {
            return;
        }
        if (onePassword && nameOk && computerOk && FirstBoot.diskCheck === "checking") {
            waiting = true;
            return;
        }
        if (!ready) {
            return;
        }
        if (FirstBoot.state === "created" && madeWith === choices) {
            next();
            return;
        }
        making = choices;
        if (onePassword) {
            FirstBoot.createAccountWithDiskPassword(nameField.text, computerField.text, diskField.text, page.picture);
        } else {
            FirstBoot.createAccount(nameField.text, computerField.text, passwordField.text, diskSignIn.checked, hintField.text, page.picture);
        }
    }

    function goWithoutPassword() {
        if (!nameOk || !computerOk || working) {
            return;
        }
        noPasswordDialog.close();
        const wanted = choicesWith("", "");
        if (FirstBoot.state === "created" && madeWith === wanted) {
            next();
            return;
        }
        making = wanted;
        passwordField.text = "";
        confirmField.text = "";
        hintField.text = "";
        FirstBoot.createAccountWithoutPassword(nameField.text, computerField.text, diskSignIn.checked, page.picture);
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 20
        enabled: !page.working

        UI.Avatar {
            Layout.alignment: Qt.AlignTop
            size: 68
            source: page.picture
        }

        Field {
            label: qsTr("Your name")
            UI.TextField {
                id: nameField
                Layout.fillWidth: true
                size: "large"
                text: page.draft.name || ""
                maximumLength: 100
                error: nameField.text.length > 0 && !page.nameOk
                Accessible.name: qsTr("Your name")
                onAccepted: page.submit()
            }
            hint: nameField.text.length > 0 && !page.nameOk ? qsTr("A name can't contain a colon, comma, equals sign or backslash.") : ""
            hintColor: UI.Style.danger
        }

        Field {
            label: qsTr("Computer name")
            UI.TextField {
                id: computerField
                Layout.fillWidth: true
                size: "large"
                // A neutral Windows-style name, never the person's.
                text: page.draft.computer || FirstBoot.suggestedComputerName
                maximumLength: 63
                error: !page.computerOk
                Accessible.name: qsTr("Computer name")
                Accessible.description: qsTr("How it appears on your network")
                onAccepted: page.submit()
            }
            hint: page.computerOk ? qsTr("How it appears on your network") : qsTr("Use letters, numbers and hyphens, not starting or ending with a hyphen.")
            hintColor: page.computerOk ? UI.Style.inkMuted : UI.Style.danger
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: FirstBoot.encrypted
        enabled: !page.working

        UI.ListRow {
            question: true
            title: qsTr("Use one password for everything")
            description: page.onePassword ? qsTr("The same password unlocks the disk, signs you in and installs software.")
                : qsTr("The disk keeps its own password. You choose a second one for this account.")

            UI.Toggle {
                id: onePasswordSwitch
                checked: page.draft.onePassword !== false
                Accessible.name: qsTr("Use one password for everything")
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: page.onePassword
        spacing: 20
        enabled: !page.working

        Field {
            label: qsTr("Your disk password")
            UI.TextField {
                id: diskField
                Layout.fillWidth: true
                size: "large"
                revealable: true
                UI.NoPaste {}
                error: FirstBoot.diskCheck === "wrong" && !activeFocus
                Accessible.name: qsTr("Your disk password")
                Accessible.description: diskHint
                onTextChanged: {
                    page.waiting = false;
                    FirstBoot.checkDiskPassword(text);
                }
                onAccepted: page.submit()

                readonly property string diskHint: FirstBoot.diskCheck === "right" ? qsTr("That's right")
                    : FirstBoot.diskCheck === "wrong" ? qsTr("That is not the disk password yet")
                    : FirstBoot.diskCheck === "checking" ? qsTr("Checking")
                    : FirstBoot.diskCheck === "failed" ? FirstBoot.diskCheckError
                    : qsTr("Type it once more to use it for this account too.")
            }
            hint: diskField.diskHint
            hintColor: FirstBoot.diskCheck === "right" ? UI.Style.success : FirstBoot.diskCheck === "failed" ? UI.Style.danger : UI.Style.inkMuted
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !page.onePassword
        spacing: 20
        enabled: !page.working

        Field {
            label: qsTr("Password")
            UI.TextField {
                id: passwordField
                Layout.fillWidth: true
                size: "large"
                revealable: true
                UI.NoPaste {}
                Accessible.name: qsTr("Password")
                onAccepted: page.submit()
            }
            StrengthLine {
                Layout.fillWidth: true
                Layout.topMargin: 6
                password: passwordField.text
                names: [nameField.text]
            }
            hint: passwordField.text.length === 0 ? qsTr("Also used to install software and change settings.") : ""
        }

        Field {
            label: qsTr("Type it again")
            UI.TextField {
                id: confirmField
                Layout.fillWidth: true
                size: "large"
                revealable: true
                UI.NoPaste {}
                error: page.mismatch && !activeFocus
                Accessible.name: qsTr("Type the password again")
                onAccepted: page.submit()
            }
            UI.LinkButton {
                Layout.leftMargin: -4
                Layout.topMargin: 3
                visible: !page.mismatch
                text: qsTr("Continue without a password")
                size: 12
                enabled: page.nameOk && page.computerOk && !page.working
                opacity: enabled ? 1 : UI.Style.disabledOpacity
                onClicked: noPasswordDialog.open()
            }
            hint: page.mismatch ? qsTr("The passwords don't match.") : ""
            hintColor: confirmField.activeFocus ? UI.Style.inkMuted : UI.Style.danger
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: !page.onePassword
        enabled: !page.working

        Column {
            width: parent.width

            // Only with an encrypted disk: its password is then what stands
            // between someone at the computer and the account.
            UI.ListRow {
                visible: FirstBoot.encrypted
                minHeight: 54
                title: qsTr("Use my disk password to sign in")
                wrapTitle: true
                description: qsTr("One password at start-up instead of two. You'll go straight to the desktop after unlocking.")

                UI.Toggle {
                    id: diskSignIn
                    checked: FirstBoot.encrypted
                    Accessible.name: qsTr("Use my disk password to sign in")
                }
            }

            UI.ListRow {
                minHeight: 54
                title: qsTr("Password hint")
                description: qsTr("Shown on the sign-in screen after a wrong attempt")

                UI.TextField {
                    id: hintField
                    width: 220
                    placeholderText: qsTr("Optional")
                    maximumLength: 200
                    error: page.hintBad
                    Accessible.name: qsTr("Password hint")
                }
            }
        }
    }

    UI.NoPasswordDialog {
        id: noPasswordDialog
        saferText: FirstBoot.encrypted
            ? qsTr("Using your disk password to sign in is safer. You still type only one password at start-up, and your account keeps one.")
            : qsTr("Automatic sign-in is safer. Keep a password here, then turn it on in Settings > Accounts > Sign-in options.")
        onConfirmed: page.goWithoutPassword()
        onClosed: {
            if (!page.working) {
                passwordField.forceActiveFocus();
            }
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            enabled: !page.working
            onClicked: page.back()
        },
        UI.Button {
            text: qsTr("Continue")
            kind: "primary"
            enabled: page.ready
            busy: page.working || page.waiting
            onClicked: page.submit()
        }
    ]

    // A label over its field with the hint under it, as the
    // installer has them: 13px medium label, 6px gaps, 12px muted hint.
    component Field: ColumnLayout {
        property string label
        property string hint
        property color hintColor: UI.Style.inkMuted
        default property alias field: holder.data

        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Layout.preferredWidth: 1
        spacing: 6

        UI.Label {
            text: parent.label
            font.weight: UI.Style.weightMedium
        }

        ColumnLayout {
            id: holder
            Layout.fillWidth: true
            spacing: 0
        }

        UI.Label {
            Layout.fillWidth: true
            visible: parent.hint.length > 0
            text: parent.hint
            size: 12
            color: parent.hintColor
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
    }
}
