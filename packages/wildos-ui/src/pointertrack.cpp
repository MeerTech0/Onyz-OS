#include "pointertrack.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQuickItem>
#include <QStyleHints>
#include <QTouchEvent>

PointerTrack::PointerTrack(QObject *parent)
    : QObject(parent)
{
}

void PointerTrack::watch()
{
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (item == m_item) {
        return;
    }
    if (m_item) {
        m_item->removeEventFilter(this);
    }
    m_item = item;
    if (item) {
        item->installEventFilter(this);
    }
}

void PointerTrack::write(const QString &property, const QVariant &value)
{
    if (m_item) {
        m_item->setProperty(property.toUtf8().constData(), value);
    }
}

bool PointerTrack::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_item || (!m_enabled && !m_active)) {
        return false;
    }
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            if (m_keepMouse) {
                m_item->setKeepMouseGrab(true);
            }
            begin(mouse->position(), false);
        }
        break;
    }
    case QEvent::MouseMove:
        if (m_active && m_touchId < 0) {
            move(static_cast<QMouseEvent *>(event)->position());
        }
        break;
    case QEvent::MouseButtonRelease:
        if (m_active && m_touchId < 0 && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            move(static_cast<QMouseEvent *>(event)->position());
            m_keepRelease = false;
            finish(false);
            if (m_keepMouse && m_item) {
                m_item->setKeepMouseGrab(false);
            }
            if (m_keepRelease && m_item) {
                m_item->ungrabMouse();
                return true;
            }
        }
        break;
    case QEvent::UngrabMouse:
        if (m_touchId < 0) {
            finish(true);
        }
        break;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        const auto points = static_cast<QTouchEvent *>(event)->points();
        for (const QEventPoint &point : points) {
            if (point.state() == QEventPoint::Pressed && !m_active) {
                begin(point.position(), true);
                m_touchId = point.id();
                // A page that starts to scroll takes the touch over, which
                // sends the item no event.
                const auto *device = static_cast<QTouchEvent *>(event)->pointingDevice();
                disconnect(m_taken);
                m_taken = connect(device, &QPointingDevice::grabChanged, this,
                                  [this](QObject *grabber, QPointingDevice::GrabTransition change, const QPointerEvent *, const QEventPoint &taken) {
                                      if (grabber == m_item && taken.id() == m_touchId && taken.state() != QEventPoint::Released
                                          && (change == QPointingDevice::UngrabExclusive || change == QPointingDevice::CancelGrabExclusive)) {
                                          finish(true);
                                      }
                                  });
            } else if (m_active && point.id() == m_touchId) {
                move(point.position());
                if (point.state() == QEventPoint::Released) {
                    finish(false);
                }
            }
        }
        break;
    }
    case QEvent::TouchCancel:
        if (m_touchId >= 0) {
            finish(true);
        }
        break;
    default:
        break;
    }
    return false;
}

void PointerTrack::begin(const QPointF &position, bool touch)
{
    finish(true);
    m_touchId = -1;
    m_start = position;
    m_clock.start();
    m_trail = {{0, position}};
    m_active = true;
    Q_EMIT activeChanged();
    Q_EMIT started(position.x(), position.y(), touch);
}

void PointerTrack::move(const QPointF &position)
{
    const QPointF distance = position - m_start;
    if (m_trail.last().position != position) {
        const qint64 now = m_clock.elapsed();
        m_trail.append({now, position});
        while (m_trail.size() > 1 && now - m_trail.first().time > 80) {
            m_trail.removeFirst();
        }
    }
    if (!m_dragging && distance.manhattanLength() >= QGuiApplication::styleHints()->startDragDistance()) {
        m_dragging = true;
        Q_EMIT draggingChanged();
    }
    Q_EMIT moved(distance.x(), distance.y(), position.x(), position.y());
}

void PointerTrack::finish(bool cancelled)
{
    if (!m_active) {
        return;
    }
    QPointF speed;
    const Sample first = m_trail.first();
    const Sample last = m_trail.last();
    if (!cancelled && last.time > first.time && m_clock.elapsed() - last.time <= 70) {
        speed = (last.position - first.position) * 1000.0 / (last.time - first.time);
    }
    disconnect(m_taken);
    m_active = false;
    m_touchId = -1;
    // `dragging` still says what it was while the end is dealt with.
    Q_EMIT ended(speed.x(), speed.y(), cancelled);
    Q_EMIT activeChanged();
    if (m_dragging) {
        m_dragging = false;
        Q_EMIT draggingChanged();
    }
}
