#include "spring.h"

#include <QAbstractAnimation>
#include <QtMath>

namespace
{
bool s_reduced = false;

// A frame that took longer than this was the app being busy, and the spring
// carries on from where it was seen last instead of leaping ahead.
constexpr int LongestFrame = 34;
constexpr int TrailLength = 80;
constexpr int StillFor = 70;
}

class SpringTicker : public QAbstractAnimation
{
public:
    explicit SpringTicker(Spring *spring)
        : m_spring(spring)
    {
    }
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int time) override
    {
        if (state() == Running) {
            m_spring->tick(time);
        }
    }

private:
    Spring *const m_spring;
};

Spring::Spring(QObject *parent)
    : QObject(parent)
{
}

Spring::~Spring() = default;

void Spring::setReduced(bool reduced)
{
    s_reduced = reduced;
}

bool Spring::reduced()
{
    return s_reduced;
}

void Spring::componentComplete()
{
    m_complete = true;
    setValue(m_to);
}

void Spring::setTo(qreal to)
{
    if (!qIsFinite(to) || m_to == to) {
        return;
    }
    m_to = to;
    Q_EMIT toChanged();
    if (m_complete && !m_held) {
        go();
    }
}

void Spring::setMotion(const SpringMotion &motion)
{
    if (m_motion == motion) {
        return;
    }
    m_motion = motion;
    Q_EMIT motionChanged();
}

void Spring::setVelocity(qreal velocity)
{
    if (!qIsFinite(velocity)) {
        return;
    }
    m_velocity = velocity;
    if (m_complete && !m_held) {
        go();
    }
}

void Spring::go()
{
    if (s_reduced || !m_animated || m_motion.response <= 0) {
        stop();
        setValue(m_to);
        return;
    }
    if (m_running) {
        return;
    }
    if (qAbs(m_value - m_to) < m_epsilon && qAbs(m_velocity) < m_epsilon * 12) {
        m_velocity = 0;
        setValue(m_to);
        return;
    }
    if (!m_ticker) {
        m_ticker = std::make_unique<SpringTicker>(this);
    }
    m_lastTime = 0;
    setRunning(true);
    m_ticker->start();
}

void Spring::stop()
{
    m_velocity = 0;
    if (m_running) {
        m_ticker->stop();
        setRunning(false);
    }
}

// Where a damped spring is after `seconds`, worked out exactly rather than
// stepped, so 60 Hz and 240 Hz screens draw the same movement.
void Spring::tick(int time)
{
    const qreal seconds = qBound(0, time - m_lastTime, LongestFrame) / 1000.0;
    m_lastTime = time;
    if (seconds <= 0) {
        return;
    }

    const qreal w = 2 * M_PI / m_motion.response;
    const qreal z = qBound(0.05, m_motion.damping, 1.0);
    const qreal a = m_value - m_to;
    qreal distance;
    qreal speed;
    if (z > 0.9999) {
        const qreal b = m_velocity + w * a;
        const qreal e = qExp(-w * seconds);
        distance = (a + b * seconds) * e;
        speed = (m_velocity - w * b * seconds) * e;
    } else {
        const qreal wd = w * qSqrt(1 - z * z);
        const qreal b = (m_velocity + z * w * a) / wd;
        const qreal e = qExp(-z * w * seconds);
        const qreal c = qCos(wd * seconds);
        const qreal s = qSin(wd * seconds);
        distance = e * (a * c + b * s);
        speed = e * ((b * wd - z * w * a) * c - (a * wd + z * w * b) * s);
    }

    if (qAbs(distance) < m_epsilon && qAbs(speed) < m_epsilon * 12) {
        stop();
        setValue(m_to);
        // Whoever hears of the last step may already have sent it off again.
        if (!m_running) {
            Q_EMIT settled();
        }
        return;
    }
    m_velocity = speed;
    setValue(m_to + distance);
}

void Spring::jump(qreal value)
{
    const bool changed = m_to != value;
    m_to = value;
    stop();
    setValue(value);
    if (changed) {
        Q_EMIT toChanged();
    }
}

void Spring::drag(qreal value)
{
    if (!m_held) {
        stop();
        m_held = true;
        m_trail.clear();
        m_clock.start();
        Q_EMIT heldChanged();
    }
    const qint64 now = m_clock.elapsed();
    m_trail.append({now, value});
    while (m_trail.size() > 1 && now - m_trail.first().time > TrailLength) {
        m_trail.removeFirst();
    }
    setValue(value);
}

void Spring::letGo()
{
    if (!m_held) {
        return;
    }
    m_held = false;
    const Sample first = m_trail.first();
    const Sample last = m_trail.last();
    // Held still before it was let go: placed, not thrown.
    const bool thrown = last.time > first.time && m_clock.elapsed() - last.time <= StillFor;
    m_velocity = thrown ? (last.value - first.value) * 1000.0 / (last.time - first.time) : 0;
    m_trail.clear();
    Q_EMIT heldChanged();
    go();
}

void Spring::setValue(qreal value)
{
    if (m_value != value) {
        m_value = value;
        Q_EMIT valueChanged();
    }
}

void Spring::setRunning(bool running)
{
    if (m_running != running) {
        m_running = running;
        Q_EMIT runningChanged();
    }
}
