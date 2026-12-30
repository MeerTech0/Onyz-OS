#pragma once

#include <QCoreApplication>
#include <QString>

// The driver helpers (settings-wifi-driver, settings-xbox-adapter,
// settings-facetime-camera) run as root and say what they are doing in
// English. In another language the page shows the plain word for it, which
// Settings already has translated.
inline QString driverStep(const QString &step)
{
    struct Word {
        const char *starts;
        const char *context;
        const char *text;
    };
    static constexpr Word words[] = {
        {"Checking for updates", "UpdatePage", "Checking for updates"},
        {"Downloading", "Keyboard", "Downloading"},
        {"Installing", "Keyboard", "Installing"},
        {"Preparing", "ProtectApplyingPage", "Setting up"},
        {"Starting", "WindowsModePage", "Starting"},
        {"Done", "WindowsModePage", "Done"},
    };
    for (const Word &word : words) {
        if (step.startsWith(QLatin1String(word.starts))) {
            const QString translated = QCoreApplication::translate(word.context, word.text);
            return translated == QLatin1String(word.text) ? step : translated;
        }
    }
    return step;
}
