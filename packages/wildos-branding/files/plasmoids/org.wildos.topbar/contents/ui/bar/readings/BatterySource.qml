import QtQuick
import org.kde.plasma.private.battery

// The built-in battery as the quick settings read it: Plasma's battery
// model (UPower through Solid), which reports changes as they happen, so
// nothing here polls.
Item {
    id: source

    readonly property bool hasBattery: battery.hasInternalBatteries && battery.hasCumulative
    readonly property int percent: battery.percent
    readonly property bool pluggedIn: battery.pluggedIn
    // A charge limit or a worn battery can flicker to "charging" at a few
    // milliwatts, which powerdevil turns into an estimate of hundreds of
    // hours. No laptop battery takes more than a day to charge.
    readonly property real maxChargeEstimateMsec: 24 * 60 * 60 * 1000
    readonly property bool charging: battery.state === BatteryControlModel.Charging && battery.smoothedRemainingMsec <= maxChargeEstimateMsec
    readonly property bool fullyCharged: battery.pluggedIn && battery.state === BatteryControlModel.FullyCharged
    readonly property bool notCharging: (battery.pluggedIn && battery.state === BatteryControlModel.NoCharge) || (battery.state === BatteryControlModel.Charging && !charging)
    readonly property real remainingMsec: battery.smoothedRemainingMsec

    BatteryControlModel {
        id: battery
    }
}
