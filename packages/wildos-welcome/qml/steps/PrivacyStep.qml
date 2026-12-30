import QtQuick
import QtQuick.Layouts
import WildOS.Welcome
import WildOS.UI as UI

// Your privacy. Every switch reads and writes the real setting. A switch
// Onyz OS cannot change on this computer stays locked at what is actually
// true and says why; what it has no switch for is stated as a plain fact
// rather than drawn as a switch that never moves.
StepPage {
    id: page

    signal next()
    signal back()

    // The last step (no Windows programs step on this PC): Continue reads
    // Finish.
    property bool last: false
    // The checks for that step are still running, so whether there is one
    // isn't known yet.
    property bool waiting: false
    readonly property bool finishing: FirstBoot.state === "finishing" || FirstBoot.state === "signing-in"
    readonly property bool failed: WindowsImport.planning && FirstBoot.state === "failed"

    title: qsTr("Your privacy")
    subtitle: qsTr("Everything that could leave this PC, in plain English. Change any of it later in Settings.")
    note: failed ? FirstBoot.error : Privacy.error.length > 0 ? Privacy.error : FirstBoot.state === "signing-in" ? qsTr("Signing you in.") : ""
    noteColor: failed || Privacy.error.length > 0 ? UI.Style.warning : UI.Style.inkMuted
    Component.onCompleted: focusQuietly(continueButton)

    UI.Card {
        Layout.fillWidth: true

        Column {
            width: parent.width

            UI.ListRow {
                question: true
                title: qsTr("Check for security updates")
                description: qsTr("Checks for fixes once a day. Nothing about you is sent.")

                UI.Toggle {
                    checked: Privacy.updateChecks
                    locked: !Privacy.updateChecksAvailable || Privacy.busy
                    lockedReason: Privacy.busy ? qsTr("Saving your last change") : qsTr("The update checker isn't installed on this computer.")
                    Accessible.name: qsTr("Check for security updates")
                    onToggled: Privacy.setUpdateChecks(checked)
                }
            }

            UI.ListRow {
                question: true
                title: qsTr("Send crash reports")
                description: qsTr("Only when an app crashes, with nothing personal in it.")

                UI.Toggle {
                    checked: Privacy.crashReports
                    locked: !Privacy.crashReportsAvailable
                    lockedReason: qsTr("The crash reporter isn't installed on this computer.")
                    Accessible.name: qsTr("Send crash reports")
                    onToggled: Privacy.setCrashReports(checked)
                }
            }

            UI.ListRow {
                question: true
                title: qsTr("Location for weather and maps")
                description: qsTr("Apps must still ask you before using it.")

                UI.Toggle {
                    checked: Privacy.location
                    locked: !Privacy.locationAvailable
                    lockedReason: qsTr("The location service isn't installed on this computer.")
                    Accessible.name: qsTr("Location for weather and maps")
                    onToggled: Privacy.setLocation(checked)
                }
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true

        Column {
            width: parent.width

            UI.ListRow {
                iconName: "checkmark"
                iconColor: UI.Style.success
                wrapTitle: true
                title: qsTr("Start searches this PC only")
                description: qsTr("Nothing you type in Start leaves it.")
            }

            UI.ListRow {
                iconName: "checkmark"
                iconColor: UI.Style.success
                wrapTitle: true
                title: qsTr("No account, no advertising ID, no tracking")
            }
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            enabled: !page.finishing
            onClicked: page.back()
        },
        UI.Button {
            id: continueButton
            text: page.last ? qsTr("Finish") : qsTr("Continue")
            kind: "primary"
            busy: page.waiting || page.finishing
            enabled: !page.waiting && !page.finishing
            onClicked: page.next()
        }
    ]
}
