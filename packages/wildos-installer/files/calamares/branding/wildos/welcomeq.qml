/* This PC (welcomeq). check-computer, run through the Installer singleton,
 * looks at free space, mains power, Secure Boot, BitLocker and Windows Fast
 * Startup. Windows settings that need changing come first, in amber, with
 * "Show me how"; "Check again" in the footer runs it again. The Windows
 * settings block only installing alongside Windows, through
 * alongsideBlocked in global storage, which the disk page reads.
 *
 * Calamares' own requirements (welcomeq.conf) still block the install
 * outright, and show here in red.
 *
 * This page also sets the installed system's language and formats, and the
 * time zone from the language's country, through localeq (no page of its
 * own); the first start of the installed system lets people change them.
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.Installer
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

WPage {
    id: page

    readonly property var requirements: config.requirementsModel
    readonly property bool blocked: !requirements.satisfiedMandatory
    readonly property var tz: Installer.locale
    // What needs doing first, as the page is read from the top.
    readonly property var ordered: Installer.checks.filter(c => c.status === "warn")
        .concat(Installer.checks.filter(c => c.status !== "warn"))
    readonly property int warnings: Installer.checks.filter(c => c.status === "warn").length
    readonly property int windowsWarnings: Installer.checks.filter(c => c.status === "warn"
        && ["bitlocker", "faststartup", "dirty", "space"].indexOf(c.id) >= 0).length

    title: qsTr("This PC")
    subtitle: {
        if (Installer.checking && Installer.checks.length === 0)
            return qsTr("Checking this computer.");
        if (blocked)
            return qsTr("Onyz OS cannot be installed on this computer");
        if (Installer.alongsideBlocked !== "") {
            if (windowsWarnings === 1)
                return qsTr("One thing in Windows needs changing before Onyz OS can sit beside it. Replacing Windows needs no change.");
            if (windowsWarnings === 2)
                return qsTr("Two things in Windows need changing before Onyz OS can sit beside it. Replacing Windows needs neither.");
            return qsTr("Three things in Windows need changing before Onyz OS can sit beside it. Replacing Windows needs none of them.");
        }
        if (warnings > 0)
            return qsTr("One thing needs your attention.");
        return qsTr("Everything is ready for Onyz OS.");
    }

    Component.onCompleted: {
        Installer.welcome = config;
        Installer.runChecks();
    }

    Connections {
        target: Installer
        function onChecksChanged() {
            if (!Installer.checking)
                Global.insert("alongsideBlocked", Installer.alongsideBlocked);
        }
    }

    // What check-computer found, in the language on screen now.
    function said(sentence, args) {
        return Language.current ? Language.text("check-computer", sentence, args || []) : sentence;
    }

    // The time zone follows the country of the language.
    readonly property string fallbackZone: "Europe/London"
    readonly property var countryFor: ({
        "en": "US", "de": "DE", "fr": "FR", "es": "ES", "it": "IT", "nl": "NL", "pt": "PT", "ja": "JP",
        "ko": "KR", "ru": "RU", "uk": "UA", "pl": "PL", "cs": "CZ", "sk": "SK", "sl": "SI", "hr": "HR",
        "sr": "RS", "hu": "HU", "ro": "RO", "bg": "BG", "el": "GR", "tr": "TR", "da": "DK", "nb": "NO",
        "sv": "SE", "fi": "FI", "et": "EE", "lt": "LT", "lv": "LV", "is": "IS", "he": "IL", "fa": "IR",
        "ar": "SA", "hi": "IN", "as": "IN", "bn": "IN", "ml": "IN", "mr": "IN", "th": "TH", "vi": "VN",
        "id": "ID", "ka": "GE", "be": "BY", "sq": "AL", "ca": "ES", "eu": "ES", "gl": "ES", "ast": "ES",
        "oc": "FR", "fur": "IT", "tg": "TJ", "si": "LK", "zh": "CN"
    })
    readonly property var zoneFor: ({
        "GB": "Europe/London", "IE": "Europe/Dublin", "US": "America/New_York", "CA": "America/Toronto",
        "AU": "Australia/Sydney", "NZ": "Pacific/Auckland", "ZA": "Africa/Johannesburg", "IN": "Asia/Kolkata",
        "DE": "Europe/Berlin", "AT": "Europe/Vienna", "CH": "Europe/Zurich", "FR": "Europe/Paris",
        "BE": "Europe/Brussels", "NL": "Europe/Amsterdam", "LU": "Europe/Luxembourg", "ES": "Europe/Madrid",
        "PT": "Europe/Lisbon", "BR": "America/Sao_Paulo", "AR": "America/Argentina/Buenos_Aires",
        "MX": "America/Mexico_City", "IT": "Europe/Rome", "DK": "Europe/Copenhagen", "NO": "Europe/Oslo",
        "SE": "Europe/Stockholm", "FI": "Europe/Helsinki", "IS": "Atlantic/Reykjavik", "EE": "Europe/Tallinn",
        "LV": "Europe/Riga", "LT": "Europe/Vilnius", "PL": "Europe/Warsaw", "CZ": "Europe/Prague",
        "SK": "Europe/Bratislava", "HU": "Europe/Budapest", "SI": "Europe/Ljubljana", "HR": "Europe/Zagreb",
        "RS": "Europe/Belgrade", "RO": "Europe/Bucharest", "BG": "Europe/Sofia", "GR": "Europe/Athens",
        "CY": "Asia/Nicosia", "TR": "Europe/Istanbul", "UA": "Europe/Kyiv", "BY": "Europe/Minsk",
        "RU": "Europe/Moscow", "AL": "Europe/Tirane", "IL": "Asia/Jerusalem", "IR": "Asia/Tehran",
        "SA": "Asia/Riyadh", "AE": "Asia/Dubai", "EG": "Africa/Cairo", "JP": "Asia/Tokyo", "KR": "Asia/Seoul",
        "CN": "Asia/Shanghai", "TW": "Asia/Taipei", "HK": "Asia/Hong_Kong", "VN": "Asia/Ho_Chi_Minh",
        "TH": "Asia/Bangkok", "ID": "Asia/Jakarta", "GE": "Asia/Tbilisi", "TJ": "Asia/Dushanbe",
        "LK": "Asia/Colombo", "BD": "Asia/Dhaka", "MY": "Asia/Kuala_Lumpur", "PH": "Asia/Manila", "NG": "Africa/Lagos", "MA": "Africa/Casablanca"
    })
    onTzChanged: setRegion()
    Connections {
        target: Language
        function onChanged() {
            page.setRegion();
            // The model does not say that its sentences changed.
            refused.model = null;
            refused.model = Qt.binding(function() { return page.requirements; });
        }
    }
    function setRegion() {
        if (!tz)
            return;
        var conf = Global.value("localeConf");
        var lang = Language.code || (conf && conf.LANG ? String(conf.LANG).split(".")[0] : "");
        var country = lang.split("_")[1] || countryFor[lang.split("_")[0]] || "";
        tz.setCurrentLocation(zoneFor[country] || fallbackZone);
        // Said outright: Calamares works the formats out from the time zone,
        // which Catalan shares with Spanish and Tamil with Hindi.
        if (Language.code) {
            tz.currentLanguageCode = Language.code + ".UTF-8";
            tz.currentLCCode = Language.code + ".UTF-8";
        }
    }

    // What Calamares itself refuses: too little memory or disk, not root.
    WCard {
        visible: page.blocked

        Repeater {
            id: refused
            model: page.requirements
            delegate: WCheck {
                required property bool satisfied
                required property bool mandatory
                required property string negatedText
                visible: !satisfied && mandatory
                result: "bad"
                title: negatedText
            }
        }
    }

    WCard {
        id: checks
        visible: page.ordered.length > 0
        // Often the page has nothing to press, and Tab still has to land on
        // something that says what was found.
        activeFocusOnTab: true
        Accessible.role: Accessible.List
        Accessible.name: page.title
        Accessible.description: [page.subtitle].concat(page.ordered.map(c => page.said(c.title) + ". " + page.said(c.detail, c.args))).join(" ")

        UI.FocusRing {
            parent: checks
            targetRadius: UI.Style.radiusMd
            visible: checks.visualFocus
        }

        Repeater {
            model: page.ordered
            delegate: WCheck {
                required property var modelData
                result: modelData.status
                title: page.said(modelData.title)
                description: page.said(modelData.detail, modelData.args)
                help: modelData.help || ""
            }
        }
    }

    Item { Layout.fillHeight: true }
}
