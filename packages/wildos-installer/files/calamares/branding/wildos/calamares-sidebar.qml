/* The installer's step list, the left side of the sheet.
 *
 * Calamares has one entry per module, more than people need to see, so
 * several modules share a step here. The ranges follow the sequence in
 * settings.conf and must change with it: keyboardq, notesqml@licence,
 * welcomeq and localeq (no page), notesqml@setup, partition,
 * notesqml@encryption, then summaryq, the install itself and finishedq.
 *
 * Your setup (notesqml@setup) is one module showing up to four screens.
 * Their names show under the step while the person is in it, so the list
 * keeps its seven steps whatever is answered (Installer.setupPages).
 */
import io.calamares.ui 1.0
import io.calamares.core 1.0

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import WildOS.UI as UI
import WildOS.Installer

Rectangle {
    id: sideBar

    // Calamares takes the panel's width from here (see setDimension()).
    implicitWidth: 248
    color: Qt.rgba(9 / 255, 11 / 255, 15 / 255, 0.28)
    topLeftRadius: 20
    bottomLeftRadius: 20

    readonly property int current: ViewManager.currentStepIndex
    readonly property int setupStep: 4
    readonly property int diskStep: 5
    readonly property int encryptionStep: 6
    readonly property int installStep: 8
    readonly property int finishedStep: 9
    // The step of the list each step of Calamares belongs to.
    readonly property var shownAs: [0, 1, 2, 2, 3, 4, 5, 6, 6, 6]
    readonly property var setupNames: ({ ask: qsTr("Questions"), win: qsTr("Windows programs"), game: qsTr("Games"), apps: qsTr("Apps") })

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: UI.Style.borderSubtle
    }

    UI.StepList {
        anchors.fill: parent
        title: qsTr("Install Onyz OS")
        logo: Qt.resolvedUrl("mark.png")
        current: sideBar.shownAs[Math.max(0, Math.min(sideBar.current, sideBar.finishedStep))]
        finished: sideBar.current === sideBar.finishedStep && Installer.finished !== null && !Installer.finished.failed
        steps: [
            { label: qsTr("Language and keyboard") },
            { label: qsTr("Terms") },
            { label: qsTr("This PC") },
            { label: qsTr("Your setup"), subs: Installer.setupPages.map(id => ({ label: sideBar.setupNames[id], current: id === Installer.setupPage })) },
            { label: qsTr("Where to install") },
            { label: qsTr("Disk password") },
            { label: qsTr("Install") }
        ]

        SideLink {
            text: sideBar.current === sideBar.diskStep ? qsTr("Help choosing") : qsTr("Get help")
            iconName: "help"
            onClicked: Installer.openHelp(sideBar.current === sideBar.diskStep ? "choosing"
                                          : sideBar.current === sideBar.encryptionStep ? "encryption" : "general",
                                          Qt.resolvedUrl("HelpPanel.qml"))
        }

        // Only distribution developers run Calamares with -d, and they need a way into the debug window.
        SideLink {
            visible: typeof debug !== "undefined" && debug.enabled
            text: qsTr("Debug information")
            iconName: "list"
            onClicked: debug.toggle()
        }

        SideLink {
            visible: sideBar.current < sideBar.installStep
            text: qsTr("Close the installer")
            iconName: "cross"
            // Nothing has been chosen on the first page, so nothing is asked.
            onClicked: sideBar.current === 0 ? Installer.quitNow() : ViewManager.quit()
        }
    }

    // A link with an icon.
    component SideLink: T.AbstractButton {
        id: link
        property string iconName

        Layout.fillWidth: true
        implicitHeight: Math.max(28, implicitContentHeight + 8)
        leftPadding: 4
        rightPadding: 4
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.Link
        Accessible.name: text

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        background: Item {
            UI.FocusRing {
                visible: link.visualFocus
                targetRadius: UI.Style.radiusXs
            }
        }
        contentItem: RowLayout {
            spacing: 9
            UI.Icon {
                name: link.iconName
                color: UI.Style.accentText
            }
            UI.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                maximumLineCount: 2
                text: link.text
                color: UI.Style.accentText
                font.underline: link.hovered
            }
        }
    }
}
