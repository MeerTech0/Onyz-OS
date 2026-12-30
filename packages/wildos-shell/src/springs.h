#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

// The shell's side of KWin's wildos_springs effect, which moves windows,
// quick settings and notifications on the desktop: a window can't move
// itself, so what a finger does to it is passed on. Nothing waits for an
// answer, and without the effect nothing travels and all else still works.
class Springs : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // Where the taskbar on `screen` has each app's button: {"desktop id":
    // rect}, in desktop coordinates, and "" for the next new one.
    Q_INVOKABLE void setButtons(const QString &screen, const QVariantMap &buttons);
    // `panel` is under the hand, this far towards the edge it came from.
    Q_INVOKABLE void hold(const QString &panel, qreal offset);
    // Let go, at this speed in pixels a second; `away` when it is closing.
    Q_INVOKABLE void letGo(const QString &panel, qreal velocity, bool away);

private:
    void tell(const QString &method, const QVariantList &arguments);
    QHash<QString, QString> m_sent;
};
