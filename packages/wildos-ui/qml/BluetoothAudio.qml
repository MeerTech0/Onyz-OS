import QtQuick
import org.kde.plasma.private.volume as Audio

// Which Bluetooth devices carry sound, by address. When headphones reconnect
// by themselves the kernel can leave out the event that says so, and BlueZ
// then reports a device that is playing as not connected
// (github.com/bluez/bluez/issues/2485). PipeWire knows better, so a screen
// that shows whether a device is connected asks here as well. It can go once
// every kernel Onyz OS installs has the fix.
Item {
    id: root

    visible: false

    property var addresses: []

    function connected(device: var): bool {
        return !!device && (device.connected || (!!device.address && addresses.includes(device.address.toUpperCase())));
    }

    function refresh(): void {
        const found = [];
        for (const group of [outputs, inputs]) {
            for (let i = 0; i < group.count; ++i) {
                const entry = group.objectAt(i);
                if (entry && entry.address && !found.includes(entry.address)) {
                    found.push(entry.address);
                }
            }
        }
        if (found.sort().join() !== addresses.join()) {
            addresses = found;
        }
    }

    Component {
        id: audioEntry

        QtObject {
            required property var model
            readonly property var properties: model.PulseObject && model.PulseObject.properties ? model.PulseObject.properties : ({})
            readonly property string address: properties["device.api"] === "bluez5" && properties["api.bluez5.connection"] === "connected"
                ? String(properties["api.bluez5.address"] || "").toUpperCase() : ""
            onAddressChanged: later.restart()
        }
    }

    Instantiator {
        id: outputs
        model: Audio.SinkModel {}
        delegate: audioEntry
        onObjectAdded: later.restart()
        onObjectRemoved: later.restart()
    }

    Instantiator {
        id: inputs
        model: Audio.SourceModel {}
        delegate: audioEntry
        onObjectAdded: later.restart()
        onObjectRemoved: later.restart()
    }

    // Once per batch, after the models have settled.
    Timer {
        id: later
        interval: 0
        onTriggered: root.refresh()
    }
}
