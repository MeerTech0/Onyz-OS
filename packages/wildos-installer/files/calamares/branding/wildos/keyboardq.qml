/* Language and keyboard, the first page: the language on the left, the
 * keyboard on the right and a box to try the keys below. Picking a language
 * switches the whole installer at once and picks its keyboard, and decides
 * the language, time zone and formats of the installed system (Language in
 * the WildOS.Installer module). Its list is the USB start-up menu's own,
 * each language named in itself.
 *
 * Picking a layout applies it straight away (Calamares sets it in the live
 * session), so the box and the disk password later on use it. The picked
 * layout's variants show under it.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

WPage {
    id: page

    readonly property var layouts: config.keyboardLayoutsModel
    readonly property var variants: config.keyboardVariantsModel
    // Qt.UserRole + 1 and Qt.UserRole: where the models keep the xkb names.
    readonly property int layoutKeyRole: 257
    readonly property int variantKeyRole: 256
    property string detectedKey: ""
    property string detectedVariant: ""
    property var rows: []

    // The language's row the arrow keys are at, until it is picked.
    property string pendingLanguage: ""

    title: qsTr("Choose your language and keyboard")
    subtitle: qsTr("Onyz OS uses these from now on, and after it is installed.")
    gap: 18

    // What people search for besides a layout's name: its countries,
    // languages and the letter order on the keys ("Belgium" or "AZERTY"
    // find Belgian). Settings gets these from xkeyboard-config itself.
    readonly property var searchWords: ({
        "be": "belgium belgique belgie dutch flemish french german azerty",
        "fr": "france french azerty", "ca": "canada canadian french",
        "de": "germany deutschland german qwertz", "at": "austria german qwertz",
        "ch": "switzerland swiss schweiz suisse german french italian qwertz",
        "gb": "uk united kingdom britain british england scotland wales english", "ie": "ireland irish",
        "us": "usa united states america english", "nl": "netherlands holland dutch",
        "es": "spain espana spanish", "latam": "latin america mexico argentina colombia chile spanish",
        "pt": "portugal portuguese", "br": "brazil brasil portuguese", "it": "italy italia italian",
        "pl": "poland polska polish", "cz": "czechia czech republic czech qwertz", "sk": "slovakia slovak qwertz",
        "hu": "hungary magyar hungarian qwertz", "ro": "romania romanian", "gr": "greece greek",
        "tr": "turkey turkiye turkish", "ru": "russia russian", "ua": "ukraine ukrainian", "by": "belarus belarusian",
        "se": "sweden swedish", "no": "norway norwegian", "dk": "denmark danish", "fi": "finland finnish",
        "jp": "japan japanese", "kr": "korea korean", "cn": "china chinese", "tw": "taiwan chinese",
        "in": "india hindi", "vn": "vietnam vietnamese", "ara": "arabic", "id": "indonesia indonesian"
    })

    // The order of the letters, for the layouts people know by it.
    readonly property var letters: ({
        "fr": "AZERTY", "be": "AZERTY", "de": "QWERTZ", "at": "QWERTZ", "ch": "QWERTZ", "cz": "QWERTZ", "sk": "QWERTZ",
        "hu": "QWERTZ", "si": "QWERTZ", "hr": "QWERTZ", "us": "QWERTY", "gb": "QWERTY", "ie": "QWERTY", "au": "QWERTY",
        "nz": "QWERTY", "za": "QWERTY", "ca": "QWERTY", "es": "QWERTY", "latam": "QWERTY", "pt": "QWERTY", "br": "QWERTY",
        "it": "QWERTY", "nl": "QWERTY", "pl": "QWERTY", "ro": "QWERTY", "se": "QWERTY", "no": "QWERTY", "dk": "QWERTY",
        "fi": "QWERTY", "is": "QWERTY", "ee": "QWERTY"
    })

    // Layouts for languages whose keyboard is not named after the country
    // or the language code.
    readonly property var layoutFor: ({
        "en": "us", "en_US": "us", "en_GB": "gb", "en_AU": "au", "en_CA": "ca", "en_IE": "ie",
        "en_IN": "in", "en_NZ": "nz", "en_ZA": "za", "ast": "es", "ca": "es", "eu": "es", "gl": "es",
        "cs": "cz", "da": "dk", "el": "gr", "eo": "epo", "et": "ee", "fa": "ir", "he": "il", "hi": "in",
        "as": "in", "bn": "in", "ml": "in", "mr": "in", "ja": "jp", "ka": "ge", "ko": "kr", "nb": "no",
        "oc": "fr", "fur": "it", "si": "lk", "sl": "si", "sq": "al", "sr": "rs", "sv": "se", "tg": "tj",
        "uk": "ua", "vi": "vn", "zh_CN": "cn", "zh_TW": "tw", "be": "by", "ar": "ara", "id": "us",
        "nl": "us", "pt_BR": "br", "pt_PT": "pt", "es_AR": "latam", "es_MX": "latam"
    })

    function cell(model, row, role) {
        return model.data(model.index(row, 0), role);
    }

    function pickFromLanguage() {
        // The list of languages says which keyboard goes with each.
        var known = Language.code ? Language.current : ({});
        var conf = Global.value("localeConf");
        var lang = conf && conf.LANG ? String(conf.LANG).split(".")[0] : "en_GB";
        var candidates = [known.layout, layoutFor[lang], lang.split("_")[1], lang.split("_")[0], "gb"];
        for (var i = 0; i < candidates.length; ++i) {
            var key = candidates[i] ? String(candidates[i]).toLowerCase() : "";
            for (var r = 0; key !== "" && r < layouts.rowCount(); ++r) {
                if (cell(layouts, r, layoutKeyRole) === key) {
                    detectedKey = key;
                    detectedVariant = i === 0 && known.variant ? known.variant : "";
                    layouts.currentIndex = r;
                    pickVariant(detectedVariant);
                    return;
                }
            }
        }
    }

    // "" is the layout as it comes.
    function pickVariant(key) {
        for (var v = 0; v < variants.rowCount(); ++v) {
            if ((cell(variants, v, variantKeyRole) || "") === key) {
                variants.currentIndex = v;
                return;
            }
        }
    }

    // Every layout by name, the one that goes with the language and English
    // (US) first, being the likeliest. The picked one stays where it is in
    // the list, so the arrow keys can move through it, with its variants
    // under it.
    function rebuildRows() {
        const query = keyboards.query.trim().toLowerCase();
        const current = layouts.currentIndex;
        const matches = (label, key) => query === "" || label.toLowerCase().indexOf(query) >= 0
            || !!key && (key === query || (searchWords[key] || "").indexOf(query) >= 0);
        // By its English name too, which is what guides and forums use.
        const hit = (english, key) => matches(Language.layoutName(english), key) || matches(english, key);
        const rank = key => key === detectedKey ? 0 : key === "us" ? 1 : 2;

        const known = [];
        for (let r = 0; r < layouts.rowCount(); ++r) {
            const english = cell(layouts, r, Qt.DisplayRole);
            const key = cell(layouts, r, layoutKeyRole);
            known.push({ layout: r, variant: -1, key: key, english: english, label: Language.layoutName(english), detail: letters[key] || "" });
        }
        known.sort((a, b) => rank(a.key) - rank(b.key) || a.label.localeCompare(b.label));

        const out = [];
        for (const row of known) {
            if (hit(row.english, row.key))
                out.push(row);
            if (row.layout !== current)
                continue;
            for (let v = 0; v < variants.rowCount(); ++v) {
                const english = cell(variants, v, Qt.DisplayRole);
                if (cell(variants, v, variantKeyRole) && hit(english, row.key))
                    out.push({ layout: current, variant: v, label: Language.layoutName(english), detail: "", indent: true });
            }
        }
        rows = out;
        keyboards.show(out, out.findIndex(isPicked));
    }

    function isPicked(row) {
        if (row.layout !== layouts.currentIndex)
            return false;
        var vkey = variants.currentIndex >= 0 ? cell(variants, variants.currentIndex, variantKeyRole) : "";
        return row.variant < 0 ? !vkey : row.variant === variants.currentIndex;
    }

    function pick(row) {
        if (row.layout !== layouts.currentIndex)
            layouts.currentIndex = row.layout;
        if (row.variant >= 0)
            variants.currentIndex = row.variant;
        else
            pickVariant("");
        rebuildRows();
    }

    // The languages, in the menu's order, with their English names beside
    // the ones that are not English already.
    property var shownLanguages: []
    function rebuildLanguages() {
        const query = languages.query.trim().toLowerCase();
        shownLanguages = Language.available
            .filter(l => query === "" || l.name.toLowerCase().indexOf(query) >= 0 || l.english.toLowerCase().indexOf(query) >= 0)
            .map(l => ({ code: l.code, label: l.name, detail: l.english === l.name ? "" : l.english }));
        const at = pendingLanguage || Language.current.code;
        languages.show(shownLanguages, shownLanguages.findIndex(l => l.code === at));
    }

    // Switching reads every text again, so holding an arrow key down waits
    // until it stops.
    Timer {
        id: switchLanguage
        interval: 220
        onTriggered: {
            const code = page.pendingLanguage;
            page.pendingLanguage = "";
            Language.pick(code);
        }
    }

    Component.onCompleted: {
        Installer.keyboard = config;
        pickFromLanguage();
        rebuildRows();
        rebuildLanguages();
    }

    function onActivate() {
        Qt.callLater(() => {
            languages.reveal(shownLanguages.findIndex(l => l.code === Language.current.code));
            languages.focusSearch();
        });
    }
    function onLeave() {
        if (switchLanguage.running) {
            switchLanguage.stop();
            switchLanguage.triggered();
        }
    }

    Connections {
        target: Language
        function onReady() {
            page.rebuildLanguages();
        }
        function onChanged() {
            page.pickFromLanguage();
            page.rebuildRows();
            page.rebuildLanguages();
        }
    }
    Connections {
        target: page.layouts
        function onCurrentIndexChanged() { Qt.callLater(page.rebuildRows); }
    }
    Connections {
        target: page.variants
        function onModelReset() { Qt.callLater(page.rebuildRows); }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 20

        WList {
            id: languages
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("Language")
            placeholder: qsTr("Search languages")
            emptyText: qsTr("No language matches \"%1\"").arg(query)
            onQueryChanged: page.rebuildLanguages()
            onPicked: index => {
                page.pendingLanguage = page.shownLanguages[index].code;
                switchLanguage.restart();
            }
        }
        WList {
            id: keyboards
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            title: qsTr("Keyboard")
            placeholder: qsTr("Search layouts")
            emptyText: qsTr("No layout matches \"%1\"").arg(query)
            onQueryChanged: page.rebuildRows()
            onPicked: index => page.pick(page.rows[index])
        }
    }

    WField {
        Layout.fillWidth: true
        label: qsTr("Try your keys")
        //: %1 is a few characters whose keys differ between layouts.
        placeholder: qsTr("Type a few letters and symbols, for example %1").arg("@ # £")
        hint: qsTr("Your disk password is typed with this keyboard, so check the symbols you use in it.")
    }
}
