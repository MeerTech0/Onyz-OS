pragma Singleton

import QtQuick

// The sheet's own measurements, the same as the installer's. Colours, text
// sizes and the accent come from WildOS.UI, which follows the accent as soon
// as it is picked.
QtObject {
    readonly property int radiusSheet: 20
    readonly property int sheetWidth: 1040
    readonly property int sheetHeight: 720
    readonly property int sidebarWidth: 248
}
