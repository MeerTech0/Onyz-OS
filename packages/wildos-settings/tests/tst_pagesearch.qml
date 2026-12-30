// The search over the pages of Settings, which Start uses too. Run with:
// QT_QPA_PLATFORM=offscreen qmltestrunner -input tests/tst_pagesearch.qml
import QtQuick
import QtTest
import "../qml/components/Pages.js" as PageList

TestCase {
    name: "pagesearch"

    function ids(text) {
        const found = PageList.match(text, id => id !== "windowsapp");
        return found.partial ? [] : found.pages.map(p => p.id);
    }

    function test_everyPageByItsName() {
        for (const id in PageList.all) {
            if (id !== "windowsapp") {
                compare(ids(PageList.all[id].title)[0], id);
            }
        }
    }

    function test_words_data() {
        return [
            { tag: "widgets", page: "edgewidgets" },
            { tag: "top bar", page: "topbar" },
            { tag: "screensaver", page: "screensaver" },
            { tag: "screen saver", page: "screensaver" },
            { tag: "hot corners", page: "multitasking" },
            { tag: "how do i change the wallpaper", page: "background" },
            { tag: "colors", page: "colours" },
            { tag: "bluetoth", page: "bluetooth" },
        ];
    }
    function test_words(data) {
        compare(ids(data.tag)[0], data.page);
    }

    function test_everyAlphabet() {
        compare(PageList.fold("Écran, Wi-Fi"), "ecran wi fi");
        compare(PageList.fold("Панель задач"), "панель задач");
        compare(PageList.fold("الشاشة"), "الشاشة");
        compare(PageList.matchLevel(["壁纸"], ["桌面壁纸"], 3), 1);
        compare(PageList.matchLevel(["зад"], ["панель", "задач"], 3), 1);
    }

    function test_partial() {
        verify(PageList.match("invoice display", () => true).partial);
        compare(PageList.match("zzzz", () => true).pages.length, 0);
    }
}
