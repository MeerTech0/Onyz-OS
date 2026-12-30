import QtQuick
import org.kde.plasma.plasma5support as P5Support
import "Pages.js" as PageList

// Start's way into the search of Settings. Start loads this file by address
// (wildos-branding cannot depend on wildos-settings, which depends on it),
// so it always searches the pages of the Settings that is installed.
QtObject {
    id: search

    // Pages this PC has no use for, as Pages.qml's exists() tells Settings.
    property var missing: ["windowsapp"]

    readonly property string check: {
        const needs = [
            ["startupdisk", "[ -e /usr/libexec/wildos/startup-ctl ]"],
            ["edgewidgets", "[ -e /usr/bin/wildos-edgewidgets ]"],
            ["phone", "[ -e /usr/libexec/wildos/wildos-link ]"],
            ["mirroredfolders", "[ -e /usr/libexec/wildos/wildos-link ] && [ -e /usr/bin/syncthing ]"],
            ["memory", "grep -q /dev/zram /proc/swaps"]
        ];
        for (const id in PageList.all) {
            const module = PageList.all[id].kcm || PageList.all[id].window;
            if (module) {
                needs.push([id, "ls /usr/lib/*/qt6/plugins/plasma/kcms/*/" + module + ".so"]);
            }
        }
        return needs.map(n => "{ " + n[1] + "; } >/dev/null 2>&1 || echo " + n[0]).join("; ");
    }

    readonly property P5Support.DataSource checker: P5Support.DataSource {
        engine: "executable"
        connectedSources: [search.check]
        onNewData: (source, data) => {
            search.missing = ["windowsapp"].concat(String(data.stdout).split("\n").filter(id => id.length > 0));
            disconnectSource(source);
        }
    }

    // The pages for what was typed, best first: { page, title, place,
    // titled, exact, slip }. Nothing when no page has every word, as the
    // words are then more likely about a file.
    // Kept for the same words, as Start asks again whenever more results
    // for them arrive.
    property var last: ({ text: "", missing: null, pages: [] })
    function find(text: string): var {
        if (last.text !== text || last.missing !== missing) {
            last = { text: text, missing: missing, pages: search.look(text) };
        }
        return last.pages;
    }

    function look(text: string): var {
        const found = PageList.match(text, id => !missing.includes(id));
        return found.partial ? [] : found.pages.map(p => ({
            page: p.id,
            title: p.title,
            place: PageList.trail(p.id).slice(0, -1).map(id => PageList.shown()[id].title).join(" › "),
            titled: p.titled,
            exact: p.exact,
            slip: p.slip
        }));
    }
}
