#pragma once

#include <QHash>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QString>

#include <functional>

// The opening screen of the apps on their way: the app's icon in the middle
// of the screen, one line, and what the person can do. KWin draws it
// (wildos-shell's wildos_opening effect, org.wildos.Opening), so it moves
// smoothly while this PC is busy starting Windows, and it opens the app's
// window out of the icon. This says what to show and passes on what the
// person pressed.
//
// Without the effect (another compositor, effects turned off) apps simply
// open when they are ready, and the messages that need an answer come as
// notifications.
class Opening : public QObject
{
    Q_OBJECT

public:
    struct Button {
        QString id;
        QString text;
        bool operator==(const Button &) const = default;
    };
    struct State {
        QString line;
        QString detail;
        QList<Button> buttons;
        // What Esc does.
        QString escape;
        // The words are due; an app that opens quickly shows only its icon.
        bool words = false;
        // Something is still going on; not with a message that needs the
        // person.
        bool ring = true;
        bool operator==(const State &) const = default;
    };

    explicit Opening(QObject *parent = nullptr);

    void show(quint32 token, const QString &appId, const QString &title, const QIcon &icon, const State &state);
    void update(quint32 token, const State &state);
    // The app's window is ready: `then` puts it on screen, once KWin knows
    // to open it out of the icon (or at once, with nobody to tell).
    void open(quint32 token, const std::function<void()> &then);
    // The app's window is on screen: nothing more to say for it.
    void opened(quint32 token) { m_items.remove(token); }
    // Over without a window opening: the icon goes back where it came from,
    // or fades where it is.
    void finish(quint32 token, bool back);

    State state(quint32 token) const { return m_items.value(token).state; }
    bool showing(quint32 token) const { return m_items.contains(token); }

Q_SIGNALS:
    void action(quint32 token, const QString &action);

private Q_SLOTS:
    void pressed(const QString &id, const QString &action);
    void notificationPressed(uint notification, const QString &action);

private:
    struct Item {
        QString appId;
        QString title;
        QIcon icon;
        State state;
        // KWin said it can't show it.
        bool alone = false;
        uint notification = 0;
    };
    QString idOf(quint32 token) const;
    void send(const QString &method, const QList<QVariant> &arguments, const std::function<void(bool)> &done = {}, int timeout = -1);
    QString json(const Item &item) const;
    void notify(quint32 token);
    void withdraw(Item &item);

    QHash<quint32, Item> m_items;
};
