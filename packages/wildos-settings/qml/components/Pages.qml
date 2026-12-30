pragma Singleton

import QtQuick
import WildOS.Settings
import "Pages.js" as PageList

// The pages listed in Pages.js, for the QML of Settings, and which of them
// this computer has.
QtObject {
    id: pages

    readonly property var navigation: PageList.navigation
    readonly property var all: PageList.all
    readonly property var shown: PageList.shown()

    function page(id) {
        return shown[id] || null;
    }

    function exists(id) {
        const p = all[id];
        if (!p) {
            return false;
        }
        if (p.kcm) {
            return KcmHost.available(p.kcm);
        }
        if (p.window) {
            return KcmHost.available(p.window);
        }
        if (id === "windowsapp") {
            return Navigator.subject.length > 0;
        }
        if (id === "startupdisk") {
            return StartupDisk.installed;
        }
        if (id === "edgewidgets") {
            return EdgeWidgets.installed;
        }
        if (id === "phone") {
            return PhoneLink.installed;
        }
        if (id === "memory") {
            return SaveMemory.available;
        }
        if (id === "mirroredfolders") {
            return MirroredFolders.installed;
        }
        return true;
    }

    function children(id) {
        const p = all[id];
        return p && p.children ? p.children.filter(exists) : [];
    }

    function resolve(id) {
        return PageList.resolve(id);
    }

    function category(id) {
        return PageList.category(id);
    }

    function trail(id) {
        return PageList.trail(id);
    }

    function location(id) {
        return PageList.location(id);
    }

    function find(text) {
        const found = PageList.match(text, exists);
        return { ids: found.pages.map(p => p.id), partial: found.partial };
    }

    function textMatch(tokens, text) {
        return PageList.textMatch(tokens, text);
    }

    function settingTokens(id, text) {
        return PageList.settingTokens(id, text);
    }
}
