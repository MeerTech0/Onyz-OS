import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

// The left column of the sheet: the installer's list of steps, on the same
// sunken glass.
Item {
    id: sidebar

    property alias title: list.title
    property alias steps: list.steps
    property alias current: list.current
    // The first boot setup session has no later: there is no account yet.
    property bool canLeave: true

    // Onyz OS asks once, but never traps anyone: this closes the welcome
    // without marking it done, so it comes back at the next sign-in.
    signal later()

    implicitWidth: Metrics.sidebarWidth
    implicitHeight: list.implicitHeight

    Rectangle {
        anchors.fill: parent
        topLeftRadius: Metrics.radiusSheet - 1
        bottomLeftRadius: Metrics.radiusSheet - 1
        color: UI.Style.surfaceSunken
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: UI.Style.borderSubtle
    }

    UI.StepList {
        id: list
        anchors.fill: parent
        logo: Qt.resolvedUrl("../../images/wild-os-icon.svg")

        UI.LinkButton {
            visible: sidebar.canLeave
            text: qsTr("Set up later")
            Accessible.description: qsTr("Closes the welcome. It opens again the next time you sign in.")
            onClicked: sidebar.later()
        }
    }
}
