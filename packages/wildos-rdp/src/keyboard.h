#pragma once

#include <QObject>

// The keyboard layout in use on the desktop, as Windows names it. KWin keeps
// the person's list and says when they switch.
class Keyboard : public QObject
{
    Q_OBJECT

public:
    explicit Keyboard(QObject *parent = nullptr);
    quint32 layout() const;

Q_SIGNALS:
    void changed(quint32 layout);

private Q_SLOTS:
    void switched(uint index);
    void listChanged();

private:
    void set(quint32 layout);
    quint32 m_layout = 0;
    uint m_index = 0;
};
