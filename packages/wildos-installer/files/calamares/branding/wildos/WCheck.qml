/* One thing the installer looked at, as a row: a tick, information, or an
 * amber mark with a button for how to put it right.
 */
import QtQuick
import WildOS.Installer
import WildOS.UI as UI

UI.ListRow {
    id: check

    // "ok", "info", "warn" or "bad".
    property string result: "ok"
    // The help topic "Show me how" opens.
    property string help: ""

    wrapTitle: true
    iconName: result === "ok" ? "checkmark" : result === "info" ? "info" : result === "bad" ? "stop" : "alert"
    iconColor: result === "ok" ? UI.Style.success : result === "info" ? UI.Style.inkMuted
             : result === "bad" ? UI.Style.danger : UI.Style.warning

    UI.Button {
        visible: check.help !== ""
        text: qsTr("Show me how")
        Accessible.description: check.title
        onClicked: Installer.openHelp(check.help, Qt.resolvedUrl("HelpPanel.qml"))
    }
}
