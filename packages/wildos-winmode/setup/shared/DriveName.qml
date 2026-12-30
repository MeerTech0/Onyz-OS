import QtQml

// What to call one of Setup.driveChoices: its own name, or else the folder
// it is mounted at.
QtObject {
    function of(drive) {
        if (drive.system) {
            return qsTr("System drive");
        }
        if (drive.label) {
            return drive.label;
        }
        return drive.mount === "/home" ? qsTr("Home drive") : drive.mount.split("/").pop();
    }
}
