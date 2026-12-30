import QtQuick
import QtQuick.Layouts
import WildOS.Welcome
import WildOS.UI as UI

// Region and time. The language and keyboard were chosen in the installer
// and are not asked again; the time zone and formats start as that language
// suggests. "Find it for me" is an opt-in lookup, offered under the time
// zone only while online, saying what it sends, and never run unless
// pressed.
StepPage {
    id: page

    signal next()

    property bool applying: false
    property string applyError: ""
    readonly property bool canLookUp: FirstBoot.wifi.online && FirstBoot.zoneSource !== "internet"

    // The choices a search box leaves in its drop-down: every word typed
    // must be in the entry's name, own-language name, country or code. The
    // one in use stays, so the drop-down always has it to show.
    function narrowed(list, query, current) {
        const words = query.toLowerCase().split(/\s+/).filter(word => word.length > 0);
        if (words.length === 0) {
            return list;
        }
        return list.filter(entry => {
            const names = (entry.search || entry.text).toLowerCase();
            return entry.value === current || words.every(word => names.includes(word));
        });
    }

    title: qsTr("Region and time")
    subtitle: qsTr("Picked from your language. Check they look right.")
    note: applyError.length > 0 ? applyError : qsTr("About 3 minutes. You can change everything later.")
    noteColor: applyError.length > 0 ? UI.Style.warning : UI.Style.inkMuted
    Component.onCompleted: focusQuietly(continueButton)

    Connections {
        target: FirstBoot
        function onRegionApplied(ok, message) {
            // The Wi-Fi page applies a time zone found there too.
            if (!page.applying) {
                return;
            }
            page.applying = false;
            if (ok) {
                page.next();
            } else {
                page.applyError = message;
            }
        }
        function onRegionChanged() {
            page.applyError = "";
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 18
        rowSpacing: 16

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 6

            UI.Label {
                text: qsTr("Time zone")
                font.weight: UI.Style.weightMedium
            }

            UI.SearchField {
                id: zoneSearch
                Layout.fillWidth: true
                placeholderText: qsTr("Search by city or country")
                onAccepted: { zoneBox.forceActiveFocus(); zoneBox.popup.open(); }
                onDownPressed: { zoneBox.forceActiveFocus(); zoneBox.popup.open(); }
            }

            UI.ComboBox {
                id: zoneBox
                Layout.fillWidth: true
                look: "field"
                model: page.narrowed(FirstBoot.zones, zoneSearch.text, FirstBoot.timeZone)
                currentIndex: model ? model.findIndex(o => o.value === FirstBoot.timeZone) : -1
                Accessible.name: qsTr("Time zone")
                onActivated: index => {
                    FirstBoot.timeZone = model[index].value;
                    zoneSearch.text = "";
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: page.canLookUp || FirstBoot.zoneSource === "internet" || FirstBoot.lookupState === "failed"
                spacing: 8

                UI.Label {
                    Layout.fillWidth: true
                    text: FirstBoot.lookupState === "failed" ? qsTr("The online service didn't answer. Pick your time zone above.")
                        : FirstBoot.zoneSource === "internet" ? qsTr("Found from your internet address.")
                        : qsTr("Sends your internet address to an online service.")
                    size: 12
                    color: FirstBoot.lookupState === "failed" ? UI.Style.danger : UI.Style.inkMuted
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }

                UI.LinkButton {
                    visible: page.canLookUp
                    enabled: FirstBoot.lookupState !== "busy"
                    text: FirstBoot.lookupState === "busy" ? qsTr("Looking it up") : qsTr("Find it for me")
                    size: 12
                    onClicked: FirstBoot.findTimeZone()
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 6

            UI.Label {
                text: qsTr("Formats")
                font.weight: UI.Style.weightMedium
            }

            UI.SearchField {
                id: formatSearch
                Layout.fillWidth: true
                placeholderText: qsTr("Search by language or country")
                onAccepted: { formatBox.forceActiveFocus(); formatBox.popup.open(); }
                onDownPressed: { formatBox.forceActiveFocus(); formatBox.popup.open(); }
            }

            UI.ComboBox {
                id: formatBox
                Layout.fillWidth: true
                look: "field"
                model: page.narrowed(FirstBoot.languages, formatSearch.text, FirstBoot.formats)
                currentIndex: model ? model.findIndex(o => o.value === FirstBoot.formats) : -1
                Accessible.name: qsTr("Formats")
                onActivated: index => {
                    FirstBoot.formats = model[index].value;
                    formatSearch.text = "";
                }
            }

            UI.Label {
                Layout.fillWidth: true
                text: qsTr("Dates, numbers, money and measurements.")
                size: 12
                color: UI.Style.inkMuted
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
    }

    UI.Label {
        Layout.fillWidth: true
        Layout.topMargin: 4
        text: qsTr("How things will look")
        size: 14
        font.weight: UI.Style.weightMedium
        Accessible.role: Accessible.Heading
    }

    UI.Card {
        Layout.fillWidth: true
        Layout.topMargin: -8

        Column {
            width: parent.width

            Repeater {
                model: [
                    { label: qsTr("Date"), key: "date" },
                    { label: qsTr("Time"), key: "time" },
                    { label: qsTr("Money"), key: "currency" },
                    { label: qsTr("Measurements"), key: "measurements" }
                ]

                UI.ListRow {
                    required property var modelData
                    minHeight: 44
                    title: modelData.label
                    status: FirstBoot.preview[modelData.key] ?? ""
                    statusColor: UI.Style.ink
                }
            }
        }
    }

    buttons: [
        UI.Button {
            id: continueButton
            // A setting that could not be saved is not worth stopping for.
            text: page.applyError.length > 0 ? qsTr("Continue anyway") : qsTr("Continue")
            kind: "primary"
            busy: page.applying
            onClicked: {
                if (page.applyError.length > 0) {
                    page.next();
                    return;
                }
                page.applying = true;
                FirstBoot.applyRegion();
            }
        }
    ]
}
