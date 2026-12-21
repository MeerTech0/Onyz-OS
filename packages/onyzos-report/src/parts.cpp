#include "parts.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QVariantMap>

namespace Parts
{
const QList<Part> &all()
{
    static const QList<Part> parts{
        {QStringLiteral("files"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Files")), {QStringLiteral("onyzos-files")}, QStringLiteral("onyzos-files")},
        {QStringLiteral("settings"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Settings")), {QStringLiteral("onyzos-settings")}, QStringLiteral("onyzos-settings")},
        {QStringLiteral("store"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Store")), {QStringLiteral("onyzos-store"), QStringLiteral("packagekitd"), QStringLiteral("flatpak")},
         QStringLiteral("onyzos-store")},
        {QStringLiteral("mail"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Mail")),
         {QStringLiteral("onyzos-mail"), QStringLiteral("evolution-source-registry"), QStringLiteral("evolution-addressbook-factory")},
         QStringLiteral("onyzos-mail")},
        // Calendar means Mail's Calendar and the calendar that opens from
        // the taskbar's clock, so the taskbar's logs come with it too.
        {QStringLiteral("calendar"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Calendar")),
         {QStringLiteral("onyzos-calendar"), QStringLiteral("onyzos-mail"), QStringLiteral("evolution-calendar-factory"), QStringLiteral("plasmashell"),
          QStringLiteral("kwin_wayland")},
         QStringLiteral("onyzos-mail"),
         {QStringLiteral("onyzos-mail"), QStringLiteral("plasmashell"), QStringLiteral("kwin_wayland")}},
        {QStringLiteral("remote"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Remote")), {QStringLiteral("onyzos-remote")}, QStringLiteral("onyzos-remote")},
        {QStringLiteral("pdf"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "PDF")), {QStringLiteral("onyzos-pdf")}, QStringLiteral("onyzos-pdf")},
        {QStringLiteral("notes"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Notes")), {QStringLiteral("onyzos-notes")}, QStringLiteral("onyzos-notes")},
        {QStringLiteral("capture"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Capture")), {QStringLiteral("onyzos-capture"), QStringLiteral("onyzos-screenshot")},
         QStringLiteral("onyzos-capture")},
        {QStringLiteral("music"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Music")), {QStringLiteral("onyzos-music")}, QStringLiteral("onyzos-music")},
        {QStringLiteral("videos"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Videos")), {QStringLiteral("onyzos-videos")}, QStringLiteral("onyzos-videos")},
        {QStringLiteral("taskmanager"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Task Manager")), {QStringLiteral("onyzos-taskmanager")}, QStringLiteral("onyzos-taskmanager")},
        {QStringLiteral("terminal"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Terminal")), {QStringLiteral("onyzos-terminal")}, QStringLiteral("onyzos-terminal")},
        {QStringLiteral("office"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Write and Tables")), {QStringLiteral("soffice.bin"), QStringLiteral("oosplash")},
         QStringLiteral("onyzos-office")},
        {QStringLiteral("windows"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Windows mode")),
         {QStringLiteral("onyzos-winmode"), QStringLiteral("onyzos-winmode-agent"), QStringLiteral("onyzos-rdp"), QStringLiteral("wild-run"),
          QStringLiteral("onyzos-appbridge")},
         QStringLiteral("onyzos-winmode")},
        {QStringLiteral("desktop"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Desktop, Start and taskbar")),
         {QStringLiteral("plasmashell"), QStringLiteral("kwin_wayland"), QStringLiteral("ksmserver"), QStringLiteral("startplasma-wayland")},
         QStringLiteral("onyzos-shell")},
        {QStringLiteral("signin"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Signing in and the lock screen")),
         {QStringLiteral("sddm"), QStringLiteral("sddm-greeter-qt6"), QStringLiteral("kscreenlocker_greet")}, QStringLiteral("onyzos-branding")},
        {QStringLiteral("network"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Wi-Fi and network")),
         {QStringLiteral("NetworkManager"), QStringLiteral("wpa_supplicant"), QStringLiteral("nm-applet")}, {}},
        {QStringLiteral("bluetooth"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Bluetooth")), {QStringLiteral("bluetoothd")}, {}},
        {QStringLiteral("sound"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Sound")),
         {QStringLiteral("pipewire"), QStringLiteral("wireplumber"), QStringLiteral("pipewire-pulse")}, {}},
        {QStringLiteral("updates"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Updates")),
         {QStringLiteral("packagekitd"), QStringLiteral("unattended-upgrade"), QStringLiteral("apt"), QStringLiteral("apt-get"),
          QStringLiteral("onyzos-store")},
         {}},
        {QStringLiteral("welcome"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Welcome")), {QStringLiteral("onyzos-welcome")}, QStringLiteral("onyzos-welcome")},
        {QStringLiteral("system"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Starting up, sleep or shutting down")), {}, {}},
        {QStringLiteral("other"), QStringLiteral(QT_TRANSLATE_NOOP("Parts", "Something else")), {}, {}},
    };
    return parts;
}

const Part &byId(const QString &id)
{
    for (const Part &part : all()) {
        if (part.id == id) {
            return part;
        }
    }
    return all().last();
}

bool known(const QString &id)
{
    for (const Part &part : all()) {
        if (part.id == id) {
            return true;
        }
    }
    return false;
}

const Part &byProgram(const QString &program)
{
    const QString name = QFileInfo(program).fileName();
    for (const Part &part : all()) {
        if (part.programs.contains(name) && !part.borrowed.contains(name)) {
            return part;
        }
    }
    return all().last();
}

QString shownName(const Part &part)
{
    return QCoreApplication::translate("Parts", part.name.toUtf8().constData());
}

QVariantList choices()
{
    QVariantList list;
    for (const Part &part : all()) {
        list.append(QVariantMap{{QStringLiteral("value"), part.id}, {QStringLiteral("text"), shownName(part)}});
    }
    return list;
}
}
