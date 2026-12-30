/* A small heading over a group on a page. */
import QtQuick
import QtQuick.Layouts
import WildOS.UI as UI

UI.Label {
    Layout.fillWidth: true
    size: 14
    font.weight: UI.Style.weightMedium
    wrapMode: Text.Wrap
    elide: Text.ElideNone
    Accessible.role: Accessible.Heading
}
