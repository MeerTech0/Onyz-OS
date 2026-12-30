#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <memory>

class QAbstractAnimation;

// How a spring feels: `response` is roughly how long it takes, in seconds,
// and `damping` how much it settles without swinging, 1 being no bounce at
// all. Style.qml holds every pair Onyz OS uses; apps name one of those and
// never write their own.
class SpringMotion
{
    Q_GADGET
    QML_VALUE_TYPE(springMotion)
    QML_STRUCTURED_VALUE
    Q_PROPERTY(qreal response MEMBER response FINAL)
    Q_PROPERTY(qreal damping MEMBER damping FINAL)

public:
    qreal response = 0.35;
    qreal damping = 1;
    bool operator==(const SpringMotion &) const = default;
};

// A number that moves the way a spring does. Set `to` and `value` goes
// there, always from where it is and as fast as it is already moving, so a
// change of mind halfway turns it round without a jump or a restart, which
// a NumberAnimation of a fixed length cannot do.
//
//     Spring { id: slide; motion: Style.springSwitch; to: control.checked ? 1 : 0 }
//     Rectangle { x: slide.value * 18 }
//
// While something is held under a finger, drag() moves it directly and
// letGo() hands it back to the spring at the speed it was thrown.
//
// With Reduce motion on, value is simply `to`.
class Spring : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged FINAL)
    Q_PROPERTY(qreal value READ value NOTIFY valueChanged FINAL)
    Q_PROPERTY(qreal velocity READ velocity WRITE setVelocity NOTIFY valueChanged FINAL)
    Q_PROPERTY(SpringMotion motion READ motion WRITE setMotion NOTIFY motionChanged FINAL)
    // How close counts as there. 0.0015 suits something that runs from 0 to
    // 1; lengths in pixels want 0.05.
    Q_PROPERTY(qreal epsilon MEMBER m_epsilon FINAL)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged FINAL)
    Q_PROPERTY(bool held READ held NOTIFY heldChanged FINAL)
    // Off, a new `to` is taken at once.
    Q_PROPERTY(bool animated MEMBER m_animated FINAL)

public:
    explicit Spring(QObject *parent = nullptr);
    ~Spring() override;

    qreal to() const { return m_to; }
    void setTo(qreal to);
    qreal value() const { return m_value; }
    qreal velocity() const { return m_velocity; }
    void setVelocity(qreal velocity);
    SpringMotion motion() const { return m_motion; }
    void setMotion(const SpringMotion &motion);
    bool running() const { return m_running; }
    bool held() const { return m_held; }

    Q_INVOKABLE void jump(qreal value);
    Q_INVOKABLE void drag(qreal value);
    Q_INVOKABLE void letGo();

    void classBegin() override { m_complete = false; }
    void componentComplete() override;

    // Settings > Accessibility > Reduce motion, from Theme.
    static void setReduced(bool reduced);
    static bool reduced();

Q_SIGNALS:
    void toChanged();
    void valueChanged();
    void motionChanged();
    void runningChanged();
    void heldChanged();
    void settled();

private:
    friend class SpringTicker;
    void go();
    void stop();
    void tick(int time);
    void setValue(qreal value);
    void setRunning(bool running);

    struct Sample {
        qint64 time;
        qreal value;
    };

    qreal m_to = 0;
    qreal m_value = 0;
    qreal m_velocity = 0;
    qreal m_epsilon = 0.0015;
    SpringMotion m_motion;
    // Made when it first moves: most springs on a page never do.
    std::unique_ptr<QAbstractAnimation> m_ticker;
    int m_lastTime = 0;
    QList<Sample> m_trail;
    QElapsedTimer m_clock;
    bool m_complete = true;
    bool m_running = false;
    bool m_held = false;
    bool m_animated = true;
};
