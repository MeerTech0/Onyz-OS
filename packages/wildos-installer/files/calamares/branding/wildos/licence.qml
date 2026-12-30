/* Terms (notesqml@licence). It says in plain words that Onyz OS is GPL
 * software with no warranty and that its makers are not liable, and the
 * person ticks the box before going on.
 *
 * The tick lives in Installer.licenceAccepted, so it starts clear on every
 * run and is still ticked after Back. Continue in the footer waits for it,
 * and the wildoslicence job, first in the install, refuses to touch the
 * disk unless wildosLicenceAccepted is in global storage.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

WPage {
    id: page

    title: qsTr("Free software, with no warranty")
    subtitle: qsTr("Onyz OS is free and open source. Here is what that means before you install it.")

    function store() {
        Global.insert("wildosLicenceAccepted", Installer.licenceAccepted);
    }
    function onActivate() { store(); }
    function onLeave() { store(); }

    Connections {
        target: Installer
        function onLicenceAcceptedChanged() { page.store(); }
    }

    WCard {
        UI.ListRow {
            wrapTitle: true
            title: qsTr("Yours to use, copy, change and share")
            description: qsTr("Released under the GNU General Public License, version 3 or later. No fee and no account.")

            UI.LinkButton {
                text: qsTr("Read the full licence")
                size: 14
                onClicked: licenceWindow.openAtWarranty()
            }
        }
        UI.ListRow {
            wrapTitle: true
            title: qsTr("It comes as it is, with no warranty")
            description: qsTr("Nobody promises that Onyz OS will work on this PC, suit a particular job or be free of faults.")
        }
        UI.ListRow {
            wrapTitle: true
            title: qsTr("The people who make it are not liable")
            description: qsTr("If files or work are lost or a PC will not start, the project and its contributors are not responsible, as far as the law allows.")
        }
        UI.ListRow {
            wrapTitle: true
            title: qsTr("Back up before you carry on")
            description: qsTr("Installing changes your disk. Copy anything you cannot afford to lose somewhere safe first.")
        }
    }

    WAccept {
        text: qsTr("I accept that Onyz OS comes with no warranty and that I install it at my own risk.")
        checked: Installer.licenceAccepted
        onToggled: on => Installer.licenceAccepted = on
    }

    UI.Note {
        Layout.fillWidth: true
        text: qsTr("Other software keeps its own terms: Brave, hardware drivers and anything you add from the Store. Windows programs need your own Windows licence and Microsoft's terms.")
    }

    Item { Layout.fillHeight: true }

    LicenceWindow { id: licenceWindow }
}
