import QtQuick
import QtQuick.Layouts
import WildOS.Mail
import WildOS.UI as UI

// The question on Mail's first screen: the address, then the password, in
// one box with its button inside. AddAccount.qml does the work and shows
// anything longer in the card below; this is only the front of it.
Item {
    id: face

    required property var setup
    property string address
    property string password
    // Changes in here, for setup's own boxes.
    signal addressEdited(string text)
    signal passwordEdited(string text)

    readonly property string step: setup.step
    readonly property bool asking: step === "email" || step === "password"
    readonly property bool typed: step === "password" ? password.length > 0 : setup.addressComplete
    readonly property bool waiting: setup.testing || setup.looking

    function focusField() {
        (step === "password" ? secret : email).forceActiveFocus();
    }

    onAddressChanged: if (email.text !== address) email.text = address
    onPasswordChanged: if (secret.text !== password) secret.text = password

    implicitHeight: column.implicitHeight

    // The words change places with the step, rising into theirs.
    readonly property string heading: step === "google" ? qsTr("Sign in with Google in your browser")
        : step === "microsoft" ? qsTr("Sign in with Microsoft in your browser")
        : step === "password" ? (setup.appPasswordHelp[setup.settings.provider] || setup.appPasswordHelp.other).name.length > 0
            ? qsTr("%1 needs an app password").arg(setup.appPasswordHelp[setup.settings.provider].name) : qsTr("And your password?")
        : qsTr("What's your email address?")
    onStepChanged: {
        words.jump(0);
        words.to = 1;
    }
    UI.Spring {
        id: words
        motion: UI.Style.springWords
        to: 1
    }

    ColumnLayout {
        id: column
        width: parent.width
        spacing: 8

        // Wider than the box where it needs to be, to stay on one line.
        Item {
            Layout.fillWidth: true
            implicitHeight: title.implicitHeight

            UI.Label {
                id: title
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth + 1, face.parent.width - 48)
                horizontalAlignment: Text.AlignHCenter
                text: face.heading
                size: 30
                font.weight: UI.Style.weightSemiBold
                color: UI.Style.inkOnWallpaper
                wrapMode: Text.WordWrap
                opacity: UI.Style.clamp01(words.value)
                transform: Translate {
                    y: (1 - words.value) * 18
                }
            }
        }
        UI.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: face.step === "email" ? qsTr("Your calendar and contacts come with it.") : face.address.trim()
            size: 15
            color: UI.Style.inkOnWallpaper
            wrapMode: Text.WordWrap
            opacity: UI.Style.clamp01(words.value) * 0.88
            transform: Translate {
                y: (1 - words.value) * 18
            }
        }

        Rectangle {
            id: box
            visible: face.asking
            Layout.fillWidth: true
            Layout.topMargin: 14
            implicitHeight: 52
            radius: UI.Style.radiusMd
            color: UI.Style.windowOpaque
            border.width: 1
            border.color: UI.Style.borderControl

            UI.FieldFocusBar {
                shown: email.activeFocus || secret.activeFocus
                radius: box.radius
            }

            component Field: UI.TextField {
                x: 4
                width: box.width - 8 - go.room
                height: box.height
                size: "large"
                background: null
                enabled: !face.waiting && face.enabled
                onAccepted: if (face.typed) face.setup.proceed()
            }
            Field {
                id: email
                visible: face.step === "email"
                placeholderText: "name@example.com"
                accessibleName: qsTr("Email address")
                inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase
                onTextChanged: if (text !== face.address) face.addressEdited(text)
            }
            Field {
                id: secret
                visible: face.step === "password"
                placeholderText: face.setup.settings.provider === "other" ? qsTr("Password") : qsTr("App password")
                revealable: true
                onTextChanged: if (text !== face.password) face.passwordEdited(text)
            }

            // Makes room for itself once there is something to go on with.
            Item {
                id: go
                readonly property real room: width > 0 ? width + 8 : 0
                x: box.width - width - 8
                y: 8
                width: Math.max(0, grow.value)
                height: box.height - 16
                clip: true
                visible: width > 1
                opacity: UI.Style.clamp01(width / 60)

                UI.Spring {
                    id: grow
                    epsilon: 0.05
                    motion: to > 0 ? UI.Style.springMakeRoom : UI.Style.springFollow
                    to: face.typed ? button.implicitWidth : 0
                }
                UI.Button {
                    id: button
                    width: Math.max(implicitWidth, go.width)
                    height: parent.height
                    kind: "primary"
                    busy: face.waiting
                    enabled: face.typed && !face.waiting && face.enabled
                    readonly property string provider: face.setup.provider
                    text: face.step === "password" ? (face.setup.testing ? qsTr("Checking") : qsTr("Sign in"))
                        : provider === "gmail" ? qsTr("Sign in with Google")
                        : provider === "outlook" ? qsTr("Sign in with Microsoft") : qsTr("Continue")
                    onClicked: face.setup.proceed()
                }
            }
        }
    }
}
