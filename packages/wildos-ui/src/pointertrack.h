#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <QVariant>

class QQuickItem;

// Follows the pointer that is pressing its parent item, ahead of the item's
// own handling, for what Qt Quick's controls leave out: how far it has been
// pulled past the end, and how fast it was moving when it let go. The item
// still gets every event.
class PointerTrack : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged FINAL)
    // Moved further than a click may, the same distance Qt Quick's own
    // controls use.
    Q_PROPERTY(bool dragging READ dragging NOTIFY draggingChanged FINAL)
    Q_PROPERTY(bool enabled MEMBER m_enabled FINAL)
    // Keeps a mouse to this item, so a page that scrolls under a drag does
    // not take it over.
    Q_PROPERTY(bool keepMouse MEMBER m_keepMouse FINAL)

public:
    explicit PointerTrack(QObject *parent = nullptr);

    void classBegin() override {}
    void componentComplete() override { watch(); }

    bool active() const { return m_active; }
    bool dragging() const { return m_dragging; }

    // Keeps the mouse button's release from the item, which then acts as if
    // the press had been called off. For `ended` only.
    Q_INVOKABLE void keepRelease() { m_keepRelease = true; }

    // Sets one of the item's properties as the item itself would. Setting it
    // from QML would take it off whatever the app has bound it to.
    Q_INVOKABLE void write(const QString &property, const QVariant &value);

Q_SIGNALS:
    void activeChanged();
    void draggingChanged();
    void started(qreal x, qreal y, bool touch);
    void moved(qreal dx, qreal dy, qreal x, qreal y);
    // Speeds in pixels a second, 0 when it was held still first.
    void ended(qreal vx, qreal vy, bool cancelled);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void watch();
    void begin(const QPointF &position, bool touch);
    void move(const QPointF &position);
    void finish(bool cancelled);

    struct Sample {
        qint64 time;
        QPointF position;
    };

    QPointer<QQuickItem> m_item;
    QElapsedTimer m_clock;
    QList<Sample> m_trail;
    QPointF m_start;
    int m_touchId = -1;
    QMetaObject::Connection m_taken;
    bool m_enabled = true;
    bool m_keepMouse = false;
    bool m_keepRelease = false;
    bool m_active = false;
    bool m_dragging = false;
};
