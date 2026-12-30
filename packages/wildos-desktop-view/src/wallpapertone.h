#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QSharedPointer>
#include <QTimer>
#include <qqmlintegration.h>

// How light the wallpaper is behind each part of the desktop, so the names
// under the icons can be read on a pale one. It looks at a very small copy
// of the wallpaper: when one is set, and now and then for wallpapers that
// change by themselves.
class WallpaperTone : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *wallpaper READ wallpaper WRITE setWallpaper NOTIFY wallpaperChanged)
    // Goes up with each new copy; read it where pale() is called.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(bool changing READ changing WRITE setChanging NOTIFY changingChanged)

public:
    explicit WallpaperTone(QObject *parent = nullptr);

    QQuickItem *wallpaper() const { return m_wallpaper; }
    void setWallpaper(QQuickItem *wallpaper);
    int revision() const { return m_revision; }
    bool changing() const { return m_changing; }
    void setChanging(bool changing);

    // Whether white text would be hard to read in this part of the desktop,
    // given in the wallpaper's own coordinates.
    Q_INVOKABLE bool pale(const QRectF &area) const;

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    void wallpaperChanged();
    void revisionChanged();
    void changingChanged();

private:
    void look();

    QPointer<QQuickItem> m_wallpaper;
    QSharedPointer<QQuickItemGrabResult> m_grab;
    QImage m_copy;
    QTimer m_soon;
    QTimer m_later;
    QTimer m_again;
    int m_revision = 0;
    bool m_changing = false;
};
