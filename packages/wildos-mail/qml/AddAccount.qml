import QtQuick
import QtQuick.Layouts
import WildOS.Mail
import WildOS.UI as UI

// Adding an account (MailMsAccount.dc, MailMsSetupManual.dc,
// MailMsSetupSync.dc, MailMsSetupDone.dc): the address, then a password
// (an app password for Gmail, iCloud, Yahoo and Fastmail), or the server
// settings for anything Mail can't find by itself, then the name people
// see. Shown over the window. The first account has no dialog: the same
// steps fill Mail's empty page over a picture (FirstAccount.qml), and the
// name people see is taken from the PC, to change later in Settings.
Item {
    id: dialog

    // email, password, manual, details, done
    property string step: "email"
    property var settings: ({})
    property bool testing: false
    property int testNumber: 0
    // The IMAP server Mail found next to the POP3 one that was typed.
    property var imapFound: null
    property string error
    property bool guessed: false
    // The provider chosen on step 1, for an address we don't recognise.
    property string picked: ""
    readonly property bool addressComplete: /^[^\s@]+@[^\s@]+\.[^\s@]{2,}$/.test(email.text.trim())
    readonly property bool recognised: addressComplete && autoConfig.providerOf(email.text.trim()) !== "other"

    // The password, app password or (for Sign in with Google or Microsoft)
    // refresh token that passed the test, kept for saving.
    property string secret

    signal finished()
    // The first account is in and its picture gone.
    signal welcomed()

    // Mail has no account yet, so this is its whole page: the part of the
    // window beside the rail, and where the reading pane is (or will be)
    // in it, for the picture to draw back to.
    property bool first: false
    property Item area: null
    property bool areaShown: true
    property var home: () => Qt.rect(0, 0, 0, 0)
    property real corner: 0
    property bool opened: false
    // Signed in, and the picture on its way out.
    property bool leaving: false
    readonly property bool faced: first && ["email", "password", "google", "microsoft"].indexOf(step) >= 0
    readonly property bool looking: autoConfig.busy
    readonly property string provider: recognised ? autoConfig.providerOf(email.text.trim()) : picked

    // The page is there from the start, without being asked for.
    function welcome() {
        first = true;
        leaving = false;
        drawBack.jump(1);
        open();
    }
    function leave() {
        if (!first || leaving) {
            return;
        }
        GoogleSignIn.cancel();
        MicrosoftSignIn.cancel();
        leaving = true;
        drawBack.to = 0;
    }
    function gone() {
        opened = false;
        leaving = false;
        first = false;
        drawBack.jump(1);
        welcomed();
    }
    UI.Spring {
        id: drawBack
        motion: UI.Style.springDrawBack
        to: 1
        onValueChanged: if (dialog.leaving && value < 0.004) Qt.callLater(dialog.gone)
    }
    function focusAddress() {
        if (first) {
            face.focusField();
        } else {
            email.forceActiveFocus();
        }
    }
    function askPassword() {
        step = "password";
        if (first) {
            face.focusField();
        } else {
            password.forceActiveFocus();
        }
    }
    onVisibleChanged: if (visible && first && step === "email") focusAddress()

    function open() {
        if (first && opened && leaving) {
            return;
        }
        step = "email";
        settings = {};
        error = "";
        picked = "";
        email.text = "";
        password.text = "";
        servers.password = "";
        opened = true;
        focusAddress();
    }
    function close() {
        GoogleSignIn.cancel();
        MicrosoftSignIn.cancel();
        opened = false;
        finished();
    }
    function choose(provider) {
        error = "";
        if (provider === "other") {
            settings = Object.assign({ provider: "other", email: email.text.trim(), user: email.text.trim() }, settings.imapHost ? settings : {});
            fillManual();
            step = "manual";
            return;
        }
        settings = autoConfig.preset(provider, email.text.trim());
        if (provider === "gmail") {
            startGoogle();
            return;
        }
        if (provider === "outlook") {
            startMicrosoft();
            return;
        }
        askPassword();
    }
    // Gmail and Google Workspace: Google's own sign-in page in the browser.
    function startGoogle() {
        settings = Object.assign({}, autoConfig.preset("gmail", email.text.trim()), { auth: "google" });
        step = "google";
        GoogleSignIn.start(email.text.trim());
    }
    // Outlook.com, Hotmail and Microsoft 365: Microsoft's own sign-in page
    // in the browser. Microsoft turned passwords off for mail apps, so
    // there is no app password way in.
    function startMicrosoft() {
        settings = Object.assign({}, autoConfig.preset("outlook", email.text.trim()), { auth: "microsoft" });
        step = "microsoft";
        MicrosoftSignIn.start(email.text.trim());
    }
    function useAppPassword() {
        GoogleSignIn.cancel();
        settings = Object.assign({}, settings, { auth: "password" });
        askPassword();
    }
    function fillManual() {
        servers.fill(Object.assign({ user: email.text.trim() }, settings));
    }
    // Signs in with what the form has.
    function testManual() {
        settings = Object.assign({}, settings, { email: email.text.trim(), provider: "other" }, servers.values());
        password.text = servers.password;
        test(servers.password);
    }
    function test(pw) {
        error = "";
        imapFound = null;
        secret = pw;
        testing = true;
        testNumber = MailEngine.testAccount(settings, pw);
    }
    readonly property var appPasswordHelp: ({
        gmail: { name: "Gmail", url: "https://myaccount.google.com/apppasswords", how: qsTr("Gmail needs an app password: a separate password just for Mail, which you can take back any time. Turn on 2-Step Verification in your Google account first, then create one.") },
        icloud: { name: "iCloud Mail", url: "https://account.apple.com", how: qsTr("iCloud needs an app-specific password. In your Apple Account, open Sign-In and Security, then App-Specific Passwords.") },
        yahoo: { name: "Yahoo Mail", url: "https://login.yahoo.com/myaccount/security/app-password", how: qsTr("Yahoo needs an app password, made in your Yahoo account's security settings.") },
        fastmail: { name: "Fastmail", url: "https://app.fastmail.com/settings/security/apps", how: qsTr("Fastmail needs an app password. In Fastmail, open Settings, Privacy and security, then Manage app passwords, and give it access to mail.") },
        aol: { name: "AOL Mail", url: "https://login.aol.com/account/security", how: qsTr("AOL needs an app password, made in your AOL account's security settings.") },
        other: { name: "", url: "", how: "" }
    })

    // Goes on with what is on screen, as its main button does.
    function proceed() {
        error = "";
        if (step === "email") {
            if (!recognised && picked.length > 0) {
                choose(picked);
            } else {
                autoConfig.lookup(email.text.trim());
            }
        } else if (step === "password") {
            test(password.text);
        } else if (step === "manual") {
            testManual();
        } else if (step === "details") {
            save();
        } else {
            close();
        }
    }
    function save() {
        const s = Object.assign({}, settings, { fullName: fullName.text.trim(), name: accountName.text.trim() || settings.email, keepAll: keepAll.checked });
        const pass = secret;
        secret = "";
        password.text = "";
        servers.password = "";
        if (!first) {
            step = "done";
        }
        MailEngine.saveAccount(s, pass);
        // Google's and Microsoft's sign-ins allowed calendars and contacts too.
        if (s.auth === "google") {
            CalendarEngine.addGoogleAccount(s.email, pass);
        } else if (s.auth === "microsoft") {
            CalendarEngine.addMicrosoftAccount(s.email, pass);
        }
    }

    visible: opened && (!first || areaShown)
    readonly property point areaAt: first && area && area.x + area.y + area.parent.x + area.parent.y + area.width >= 0 ? area.mapToItem(parent, 0, 0) : Qt.point(0, 0)
    x: areaAt.x
    y: areaAt.y
    width: parent ? parent.width - x : 0
    height: parent ? parent.height - y : 0
    z: 50

    Connections {
        target: MailEngine
        function onAccountTested(ok, message, details) {
            if (!dialog.opened || details.test !== dialog.testNumber) {
                return;
            }
            dialog.testing = false;
            if (ok) {
                if (details.smtpMechanism) {
                    dialog.settings.smtpMechanism = details.smtpMechanism;
                }
                fullName.text = dialog.settings.fullName || MailEngine.systemFullName();
                accountName.text = MailEngine.accounts.length === 0 ? qsTr("Personal") : dialog.settings.email;
                // The first account goes straight to its mail, unless the PC
                // doesn't know what the person is called.
                if (dialog.first && fullName.text.trim().length > 0) {
                    dialog.save();
                } else {
                    dialog.step = "details";
                }
            } else {
                dialog.error = message;
                dialog.imapFound = details.imapHost ? details : null;
            }
        }
    }

    Connections {
        target: GoogleSignIn
        function onSignedIn(address, refreshToken) {
            if (dialog.opened && dialog.step === "google") {
                dialog.test(refreshToken);
            }
        }
        function onFailed(message) {
            if (dialog.opened && dialog.step === "google") {
                dialog.error = message;
            }
        }
    }

    Connections {
        target: MicrosoftSignIn
        function onSignedIn(address, refreshToken) {
            if (dialog.opened && dialog.step === "microsoft") {
                dialog.test(refreshToken);
            }
        }
        function onFailed(message) {
            if (dialog.opened && dialog.step === "microsoft") {
                dialog.error = message;
            }
        }
    }

    AutoConfig {
        id: autoConfig
        onFound: function (found, wasGuessed) {
            dialog.guessed = wasGuessed;
            if (found.provider === "outlook") {
                dialog.startMicrosoft();
                return;
            }
            if (found.provider === "proton") {
                dialog.error = qsTr("Proton Mail only lets other mail apps in through Proton Mail Bridge, which needs a paid Proton plan. Mail can't use Bridge yet, so read Proton mail in your browser for now.");
                return;
            }
            dialog.settings = found;
            if (found.provider === "gmail") {
                dialog.startGoogle();
                return;
            }
            if (found.provider !== "other" || !wasGuessed) {
                if (found.provider === "other") {
                    dialog.settings.provider = "other";
                }
                dialog.askPassword();
            } else {
                dialog.fillManual();
                dialog.step = "manual";
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: !dialog.first
        color: UI.Style.scrim
    }
    MouseArea {
        anchors.fill: parent
        enabled: !dialog.leaving
        hoverEnabled: dialog.first
        acceptedButtons: Qt.AllButtons
        onWheel: event => event.accepted = true
    }
    DayPicture {
        id: picture
        anchors.fill: parent
        active: dialog.first && dialog.opened && dialog.visible
        visible: dialog.first
        shade: 0.42
        foot: 0.1
        opacity: UI.Style.clamp01(drawBack.value * 7)
        // From the whole page to the reading pane, wherever that is now.
        readonly property real gone: 1 - drawBack.value
        readonly property rect pane: gone > 0 ? dialog.home() : Qt.rect(0, 0, 0, 0)
        readonly property bool placed: pane.width > 0 && pane.height > 0
        opening: placed ? Qt.rect(pane.x * gone, pane.y * gone, width + (pane.width - width) * gone, height + (pane.height - height) * gone) : Qt.rect(0, 0, width, height)
        radius: dialog.corner + (UI.Style.radiusPanel - dialog.corner) * (placed ? gone : 0)
    }

    FirstAccount {
        id: face
        visible: dialog.faced
        enabled: !dialog.leaving
        setup: dialog
        address: email.text
        password: password.text
        onAddressEdited: text => email.text = text
        onPasswordEdited: text => password.text = text
        width: Math.min(520, parent.width - 48)
        x: Math.round((parent.width - width) / 2)
        // Kept high enough for the card, which comes and goes under it.
        y: Math.round(Math.max(16, Math.min(parent.height * 0.34 - 40, (parent.height - implicitHeight - 14 - (card.visible ? card.height : 0)) / 2)))
        opacity: UI.Style.clamp01(drawBack.value * 4 - 3)
    }

    Rectangle {
        id: card
        x: Math.round((parent.width - width) / 2)
        y: dialog.faced ? face.y + face.implicitHeight + 14 : Math.round((parent.height - height) / 2)
        visible: !dialog.faced || dialog.step !== "email" || dialog.error.length > 0 || (dialog.addressComplete && !dialog.recognised)
        enabled: !dialog.leaving
        opacity: dialog.first ? face.opacity : 1
        width: Math.min(dialog.faced ? 520 : 600, parent.width - 48)
        // Always the size of what is in it: every step is laid out to fit
        // Mail's smallest window, so nothing here ever scrolls.
        readonly property int inset: dialog.faced ? 18 : 24
        height: content.implicitHeight + inset * 2
        radius: UI.Style.radiusDialog
        // Solid: the compositor's blur can't reach what is inside this same
        // window, so glass would show the mail underneath.
        color: UI.Style.windowOpaque
        border.width: 1
        border.color: UI.Style.borderDialog

        Item {
            anchors.fill: parent
            anchors.margins: card.inset

            ColumnLayout {
                id: content
                width: card.width - card.inset * 2
                spacing: 12

                UI.Label {
                    visible: text.length > 0 && !dialog.first
                    text: dialog.step === "email" || dialog.step === "done" ? "" : dialog.step === "details" ? qsTr("Step 3 of 3") : qsTr("Step 2 of 3")
                    size: 12
                    color: UI.Style.inkMuted
                }
                UI.Label {
                    visible: !dialog.faced
                    Layout.fillWidth: true
                    text: dialog.step === "email" ? qsTr("Add an account")
                        : dialog.step === "google" ? qsTr("Sign in with Google")
                        : dialog.step === "microsoft" ? qsTr("Sign in with Microsoft")
                        : dialog.step === "password" ? (dialog.appPasswordHelp[dialog.settings.provider] || dialog.appPasswordHelp.other).name || qsTr("Sign in")
                        : dialog.step === "manual" ? qsTr("Other account")
                        : dialog.step === "details" ? qsTr("You're signed in")
                        : qsTr("You're all set")
                    size: 22
                    font.weight: UI.Style.weightSemiBold
                    wrapMode: Text.WordWrap
                }

                // Step 1 (MailMsAccount.dc, MailMsAccountTyped.dc): the
                // address alone. Once it is a whole address, one we recognise
                // goes straight on to signing in; for any other, the
                // providers appear to choose from.
                ColumnLayout {
                    visible: dialog.step === "email" && (!dialog.faced || (dialog.addressComplete && !dialog.recognised))
                    Layout.fillWidth: true
                    spacing: 12

                    UI.Label {
                        visible: !dialog.faced
                        Layout.fillWidth: true
                        text: qsTr("Mail, calendar and contacts are set up together.")
                        size: 13
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                    UI.Label {
                        visible: !dialog.faced
                        text: qsTr("Email address")
                        size: 13
                        font.weight: UI.Style.weightMedium
                    }
                    UI.TextField {
                        id: email
                        visible: !dialog.faced
                        Layout.fillWidth: true
                        placeholderText: "name@example.com"
                        inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase
                        onTextChanged: {
                            dialog.picked = "";
                            dialog.error = "";
                        }
                        onAccepted: if (continueButton.enabled) continueButton.clicked()
                    }
                    UI.Label {
                        Layout.fillWidth: true
                        visible: !dialog.addressComplete && !dialog.faced
                        text: qsTr("Start with your address. The next step appears as soon as it is complete.")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        visible: dialog.addressComplete && !dialog.recognised
                        Layout.fillWidth: true
                        spacing: 8
                        UI.Label {
                            Layout.topMargin: dialog.faced ? 0 : 4
                            text: qsTr("Who provides this address?")
                            size: 13
                            font.weight: UI.Style.weightMedium
                        }
                        UI.Label {
                            Layout.fillWidth: true
                            text: qsTr("We could not tell from %1, so choose one. Addresses we recognise skip this step and go straight to signing in.").arg(email.text.trim().split("@")[1] || "")
                            size: 12
                            color: UI.Style.inkMuted
                            wrapMode: Text.WordWrap
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 8

                            Repeater {
                                model: [
                                    { id: "gmail", name: "Gmail", note: qsTr("Sign in with Google") },
                                    { id: "outlook", name: qsTr("Outlook and Microsoft 365"), note: qsTr("Sign in with Microsoft") },
                                    { id: "icloud", name: qsTr("iCloud Mail"), note: qsTr("Uses an app-specific password") },
                                    { id: "yahoo", name: qsTr("Yahoo Mail"), note: qsTr("Uses an app password") },
                                    { id: "fastmail", name: "Fastmail", note: qsTr("Uses an app password") },
                                    { id: "other", name: qsTr("Other account"), note: qsTr("Any IMAP and SMTP mail") }
                                ]

                                delegate: ProviderTile {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    chosen: dialog.picked === modelData.id
                                    onPicked: dialog.picked = modelData.id
                                    onConfirmed: if (!autoConfig.busy) dialog.proceed()
                                }
                            }
                        }
                    }
                    // Only where it is true: Google's and Microsoft's own
                    // pages. App passwords are typed into Mail.
                    UI.Label {
                        Layout.fillWidth: true
                        visible: dialog.addressComplete && ["gmail", "outlook"].indexOf(dialog.recognised ? autoConfig.providerOf(email.text.trim()) : dialog.picked) >= 0
                        text: qsTr("You sign in on your provider's own page in a secure window, so Onyz OS never sees your password. You can remove access at any time.")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                }

                // Step 2 for Gmail: Google's page in the browser
                // (MailMsSetupSignin.dc).
                ColumnLayout {
                    visible: dialog.step === "google"
                    Layout.fillWidth: true
                    spacing: 12

                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("We've opened Google's sign-in page in your browser. Sign in there and allow access to your mail and calendar, then come back here.")
                        size: 13
                        wrapMode: Text.WordWrap
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 64
                        radius: UI.Style.radiusSm
                        color: UI.Style.surfaceRaised
                        border.width: 1
                        border.color: UI.Style.borderSubtle

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12
                            SenderBadge {
                                size: 32
                                initials: MailEngine.initialsOf(email.text.trim())
                                colourIndex: MailEngine.colourOf(email.text.trim())
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                UI.Label {
                                    Layout.fillWidth: true
                                    text: email.text.trim()
                                    size: 13
                                    font.weight: UI.Style.weightSemiBold
                                    elide: Text.ElideRight
                                }
                                UI.Label {
                                    text: dialog.testing ? qsTr("Checking your mail") : qsTr("Waiting for you to sign in")
                                    size: 12
                                    color: UI.Style.inkMuted
                                }
                            }
                            UI.Spinner {
                                size: 20
                            }
                        }
                    }
                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("Google's page names Evolution: that's the mail engine Onyz OS Mail is built on. Mail asks for your mail and your calendar, and you can take its access back in your Google account.")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                    // One under the other where they don't fit side by side.
                    Flow {
                        Layout.fillWidth: true
                        spacing: 18
                        UI.LinkButton {
                            text: qsTr("Open the page again")
                            onClicked: GoogleSignIn.reopen()
                        }
                        UI.LinkButton {
                            text: qsTr("Use an app password instead")
                            onClicked: dialog.useAppPassword()
                        }
                    }
                }

                // Step 2 for Outlook and Microsoft 365: Microsoft's page in
                // the browser, the same as Google's (MailMsSetupSignin.dc).
                ColumnLayout {
                    visible: dialog.step === "microsoft"
                    Layout.fillWidth: true
                    spacing: 12

                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("We've opened Microsoft's sign-in page in your browser. Sign in there and allow access, then come back here.")
                        size: 13
                        wrapMode: Text.WordWrap
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 64
                        radius: UI.Style.radiusSm
                        color: UI.Style.surfaceRaised
                        border.width: 1
                        border.color: UI.Style.borderSubtle

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12
                            SenderBadge {
                                size: 32
                                initials: MailEngine.initialsOf(email.text.trim())
                                colourIndex: MailEngine.colourOf(email.text.trim())
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                UI.Label {
                                    Layout.fillWidth: true
                                    text: email.text.trim()
                                    size: 13
                                    font.weight: UI.Style.weightSemiBold
                                    elide: Text.ElideRight
                                }
                                UI.Label {
                                    text: dialog.testing ? qsTr("Checking your mail") : qsTr("Waiting for you to sign in")
                                    size: 12
                                    color: UI.Style.inkMuted
                                }
                            }
                            UI.Spinner {
                                size: 20
                            }
                        }
                    }
                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("Mail asks for your mail, calendars, contacts and tasks. Onyz OS never sees your password, and you can take Mail's access back in your Microsoft account.")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                    UI.LinkButton {
                        text: qsTr("Open the page again")
                        onClicked: MicrosoftSignIn.reopen()
                    }
                }

                // Step 2: the password.
                ColumnLayout {
                    visible: dialog.step === "password"
                    Layout.fillWidth: true
                    spacing: 12

                    UI.Label {
                        visible: !dialog.faced
                        Layout.fillWidth: true
                        text: email.text.trim()
                        size: 13
                        color: UI.Style.inkMuted
                    }
                    UI.Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: (dialog.appPasswordHelp[dialog.settings.provider] || dialog.appPasswordHelp.other).how
                        size: 13
                        wrapMode: Text.WordWrap
                    }
                    UI.LinkButton {
                        visible: ((dialog.appPasswordHelp[dialog.settings.provider] || dialog.appPasswordHelp.other).url || "").length > 0
                        text: qsTr("Open the page to make one")
                        onClicked: Qt.openUrlExternally(dialog.appPasswordHelp[dialog.settings.provider].url)
                    }
                    UI.Label {
                        visible: !dialog.faced
                        text: dialog.settings.provider === "other" ? qsTr("Password") : qsTr("App password")
                        size: 13
                        font.weight: UI.Style.weightMedium
                    }
                    UI.TextField {
                        id: password
                        visible: !dialog.faced
                        Layout.fillWidth: true
                        revealable: true
                        onAccepted: if (password.text.length > 0) dialog.test(password.text)
                    }
                    RowLayout {
                        spacing: 8
                        MailIcon {
                            name: "lock"
                            size: 14
                            color: UI.Style.success
                        }
                        UI.Label {
                            Layout.fillWidth: true
                            text: MailEngine.passwordInWallet ? qsTr("Kept in this PC's password store, KWallet, not in Mail's own files.") : qsTr("Kept in a file only your account on this PC can read.")
                            size: 12
                            color: UI.Style.inkMuted
                            wrapMode: Text.WordWrap
                        }
                    }
                    UI.LinkButton {
                        visible: dialog.settings.provider === "other"
                        text: qsTr("Change server settings")
                        onClicked: {
                            dialog.fillManual();
                            dialog.step = "manual";
                        }
                    }
                }

                // Step 2 for anything else: the servers.
                ColumnLayout {
                    visible: dialog.step === "manual"
                    Layout.fillWidth: true
                    spacing: 8

                    UI.Label {
                        Layout.fillWidth: true
                        text: dialog.guessed ? qsTr("We couldn't find settings for this address, so these are a guess. Check them against what your email provider gives.") : qsTr("Enter the settings from your email provider. We fill in what we can find.")
                        size: 13
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                    ServerForm {
                        id: servers
                        Layout.fillWidth: true
                        enabled: !dialog.testing
                    }
                }

                // Step 3: the name people see.
                ColumnLayout {
                    visible: dialog.step === "details"
                    Layout.fillWidth: true
                    spacing: 10

                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("You can change any of this later in Settings.")
                        size: 13
                        color: UI.Style.inkMuted
                    }
                    UI.Label {
                        text: qsTr("Your name, as people see it")
                        size: 13
                        font.weight: UI.Style.weightMedium
                    }
                    UI.TextField {
                        id: fullName
                        Layout.fillWidth: true
                    }
                    UI.Label {
                        text: qsTr("What to call this account in Mail")
                        size: 13
                        font.weight: UI.Style.weightMedium
                    }
                    UI.TextField {
                        id: accountName
                        Layout.fillWidth: true
                    }
                    UI.SettingRow {
                        Layout.fillWidth: true
                        title: qsTr("Keep all mail on this PC")
                        description: qsTr("Read and search everything offline. Off keeps only what you open.")

                        UI.Toggle {
                            id: keepAll
                            checked: true
                        }
                    }
                }

                // Done.
                ColumnLayout {
                    visible: dialog.step === "done"
                    Layout.fillWidth: true
                    spacing: 10

                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("You can start using Mail now. Older messages keep arriving in the background.")
                        size: 13
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        visible: MailEngine.syncStatus.length > 0
                        spacing: 8
                        UI.Spinner {
                            size: 14
                        }
                        UI.Label {
                            text: MailEngine.syncStatus
                            size: 13
                        }
                    }
                }

                UI.Label {
                    Layout.fillWidth: true
                    visible: dialog.error.length > 0
                    text: dialog.error
                    size: 13
                    color: UI.Style.danger
                    wrapMode: Text.WordWrap
                }
                UI.LinkButton {
                    visible: dialog.step === "manual" && dialog.error.length > 0 && dialog.imapFound !== null
                    text: dialog.imapFound ? qsTr("Use %1").arg(dialog.imapFound.imapHost) : ""
                    onClicked: {
                        servers.useIncoming(dialog.imapFound);
                        dialog.testManual();
                    }
                }

                RowLayout {
                    visible: !dialog.faced || dialog.step !== "email"
                    Layout.fillWidth: true
                    Layout.topMargin: dialog.faced ? 0 : 8
                    spacing: 8

                    UI.Button {
                        visible: dialog.step === "done"
                        text: qsTr("Add another account")
                        onClicked: dialog.open()
                    }
                    UI.Button {
                        visible: dialog.step === "password" || dialog.step === "manual" || dialog.step === "google" || dialog.step === "microsoft"
                        text: qsTr("Back")
                        enabled: !dialog.testing
                        onClicked: {
                            GoogleSignIn.cancel();
                            MicrosoftSignIn.cancel();
                            dialog.error = "";
                            dialog.step = "email";
                            dialog.focusAddress();
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    UI.Button {
                        id: continueButton
                        visible: !dialog.faced && dialog.step !== "google" && dialog.step !== "microsoft"
                        kind: "primary"
                        busy: dialog.testing || autoConfig.busy
                        enabled: !dialog.testing && !autoConfig.busy
                            && (dialog.step !== "email" || dialog.addressComplete)
                            && (dialog.step !== "password" || password.text.length > 0)
                            && (dialog.step !== "manual" || (servers.complete && servers.password.length > 0))
                        text: dialog.step === "email" ? qsTr("Continue") : dialog.step === "details" ? qsTr("Finish")
                            : dialog.step === "done" ? qsTr("Go to Inbox") : dialog.testing ? qsTr("Checking") : qsTr("Sign in")
                        onClicked: dialog.proceed()
                    }
                    UI.Button {
                        visible: dialog.step !== "done" && !dialog.first
                        text: qsTr("Cancel")
                        enabled: !dialog.testing
                        onClicked: dialog.close()
                    }
                }
            }
        }
    }
}
