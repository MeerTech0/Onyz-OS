/* A group of rows on one card. WildOS.UI's Card rounds its rows with an
 * effect the software renderer cannot draw, and the installer has to work on
 * a PC with no graphics driver, so that is off; the rows here have no hover
 * fill to spill over the corners.
 */
import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

UI.Card {
    default property alias rows: column.data

    Layout.fillWidth: true
    clipContent: false

    contentItem: Item {
        implicitHeight: column.implicitHeight

        Column {
            id: column
            width: parent.width
        }
    }
}
