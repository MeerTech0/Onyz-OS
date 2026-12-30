import QtQuick
import QtQuick.Layouts
import WildOS.Welcome
import WildOS.UI as UI

// Make it yours: a live picture of the desktop, then the taskbar, appearance,
// accent and file names. Each choice is applied the moment it is picked, so the
// preview, the desktop behind and the sheet all change with it.
StepPage {
    id: page

    signal next()
    signal back()

    // The first step of an account's own welcome has nothing before it.
    property bool canGoBack: true
    property string time
    property string date

    title: qsTr("Make it yours")
    subtitle: qsTr("Every change shows straight away, here and on the desktop behind.")
    note: Setup.taskbarLayoutKnown ? qsTr("More of this is in Settings under Personalisation.")
        : qsTr("Onyz OS couldn't reach the taskbar, so where its icons sit can't be changed right now. It is in Settings under Personalisation.")
    Component.onCompleted: focusQuietly(continueButton)

    DesktopPreview {
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(560, page.width - 80)
        // Smaller where the sheet is short, so every choice below shows
        // without scrolling.
        Layout.preferredHeight: Math.max(120, Math.min(230, page.height - choices.implicitHeight - 238))
        leftAligned: Setup.taskbarLayout === Setup.LeftAligned
        floating: Setup.taskbarFloating
        time: page.time
        date: page.date
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("A preview of your desktop")
    }

    UI.Card {
        id: choices
        Layout.fillWidth: true

        Column {
            width: parent.width

            UI.ListRow {
                question: true
                title: qsTr("Taskbar icons")
                description: Setup.taskbarLayout === Setup.LeftAligned ? qsTr("On the left, like Windows 10") : qsTr("In the middle, like Windows 11")

                UI.Segments {
                    accessibleName: qsTr("Taskbar icons")
                    enabled: Setup.taskbarLayoutKnown
                    opacity: enabled ? 1 : UI.Style.disabledOpacity
                    current: Setup.taskbarLayout
                    model: [
                        { value: Setup.Centred, text: qsTr("Centred") },
                        { value: Setup.LeftAligned, text: qsTr("Left") }
                    ]
                    onPicked: value => Setup.setTaskbarLayout(value)
                }
            }

            UI.ListRow {
                question: true
                title: qsTr("Taskbar style")
                description: Setup.taskbarFloating ? qsTr("Rounded panels just above the edge") : qsTr("Along the edge of the screen")

                UI.Segments {
                    accessibleName: qsTr("Taskbar style")
                    current: Setup.taskbarFloating
                    model: [
                        { value: false, text: qsTr("Docked") },
                        { value: true, text: qsTr("Floating") }
                    ]
                    onPicked: value => Setup.setTaskbarFloating(value)
                }
            }

            // Automatic switches at sunrise and sunset (wildos-auto-theme).
            UI.ListRow {
                readonly property bool light: Setup.hasColourScheme("WildOSLight")

                question: true
                title: qsTr("Appearance")
                description: !light ? qsTr("The light theme is not installed on this computer")
                    : Setup.automaticTheme ? qsTr("Light by day and dark after sunset") : ""
                minHeight: 62

                UI.Segments {
                    accessibleName: qsTr("Appearance")
                    current: Setup.automaticTheme ? "auto" : Setup.colourScheme
                    model: [
                        { value: "WildOS", text: qsTr("Dark") },
                        { value: "WildOSLight", text: qsTr("Light"), enabled: parent.light },
                        { value: "auto", text: qsTr("Automatic"), enabled: parent.light }
                    ]
                    onPicked: value => value === "auto" ? Setup.setAutomaticTheme() : Setup.setColourScheme(value)
                }
            }

            UI.ListRow {
                question: true
                title: qsTr("Accent colour")

                Row {
                    readonly property string accessibleName: qsTr("Accent colour")

                    spacing: 14
                    rightPadding: 4
                    Accessible.role: Accessible.Grouping
                    Accessible.name: accessibleName

                    Repeater {
                        model: UI.Style.accents

                        UI.Swatch {
                            required property var modelData
                            size: 24
                            colour: modelData.colour
                            name: modelData.name
                            selected: Qt.colorEqual(Setup.accent, modelData.colour)
                            Accessible.checkable: true
                            onClicked: Setup.setAccent(modelData.colour)
                        }
                    }
                }
            }

            UI.ListRow {
                question: true
                title: qsTr("File name extensions")
                description: qsTr("Names look like \"%1\"").arg(Setup.showExtensions ? "holiday.jpg" : "holiday")

                UI.Segments {
                    accessibleName: qsTr("File name extensions")
                    current: Setup.showExtensions
                    model: [
                        { value: false, text: qsTr("Hidden") },
                        { value: true, text: qsTr("Shown") }
                    ]
                    onPicked: value => Setup.setShowExtensions(value)
                }
            }
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            visible: page.canGoBack
            onClicked: page.back()
        },
        UI.Button {
            id: continueButton
            text: qsTr("Continue")
            kind: "primary"
            onClicked: page.next()
        }
    ]
}
