#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QRectF>
#include <QString>
#include <QVariantList>

// The Windows apps on their way, for the taskbar. KWin shows them in the
// middle of the screen (the wildos_opening effect, org.wildos.Opening on
// org.kde.KWin); one the person has sent to wait on the taskbar shows the
// starting line on its button, with what Windows is doing as its label, and
// a click brings it back up.
// QML in plasmashell has no way to listen to a D-Bus signal, hence this.
class OpeningWatcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // [{ launch, desktopId, name, icon, line, parked }], oldest first; the
    // desktop id in lower case, as LaunchWatcher's.
    Q_PROPERTY(QVariantList openings READ openings NOTIFY openingsChanged)

public:
    explicit OpeningWatcher(QObject *parent = nullptr);

    QVariantList openings() const { return m_openings; }

    // What the effect's Waiting answers, as `openings`.
    static QVariantList parse(const QString &json);

    // Where the app's button is, in the desktop's coordinates: the icon
    // flies there.
    Q_INVOKABLE void button(const QString &launch, const QRectF &rect);
    Q_INVOKABLE void raise(const QString &launch);

Q_SIGNALS:
    void openingsChanged();

private Q_SLOTS:
    void refresh();

private:
    void send(const QString &method, const QVariantList &arguments);

    QVariantList m_openings;
    int m_asked = 0;
};
