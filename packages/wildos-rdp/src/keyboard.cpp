#include "keyboard.h"

#include "keymap.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>

namespace
{
const QString service = QStringLiteral("org.kde.keyboard");
const QString path = QStringLiteral("/Layouts");
const QString interface = QStringLiteral("org.kde.KeyboardLayouts");
}

Keyboard::Keyboard(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, interface, QStringLiteral("layoutChanged"), this, SLOT(switched(uint)));
    bus.connect(service, path, interface, QStringLiteral("layoutListChanged"), this, SLOT(listChanged()));
    // Asked before the connection, which starts with this layout. With no
    // answer the first in the list is the one in use.
    const QDBusReply<uint> now = bus.call(QDBusMessage::createMethodCall(service, path, interface, QStringLiteral("getLayout")), QDBus::Block, 500);
    m_index = now.isValid() ? now.value() : 0;
    m_layout = keymap::windowsLayout(int(m_index));
}

quint32 Keyboard::layout() const
{
    return m_layout;
}

void Keyboard::switched(uint index)
{
    m_index = index;
    set(keymap::windowsLayout(int(index)));
}

void Keyboard::listChanged()
{
    set(keymap::windowsLayout(int(m_index)));
}

void Keyboard::set(quint32 layout)
{
    if (layout && layout != m_layout) {
        m_layout = layout;
        Q_EMIT changed(layout);
    }
}
