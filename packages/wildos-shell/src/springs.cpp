#include "springs.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRectF>

void Springs::tell(const QString &method, const QVariantList &arguments)
{
    auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/wildos/Springs"),
                                                  QStringLiteral("org.wildos.Springs"), method);
    message.setArguments(arguments);
    message.setAutoStartService(false);
    QDBusConnection::sessionBus().send(message);
}

void Springs::setButtons(const QString &screen, const QVariantMap &buttons)
{
    QJsonObject all;
    for (auto it = buttons.begin(); it != buttons.end(); ++it) {
        const QRectF r = it->toRectF();
        all.insert(it.key(), QJsonArray{r.x(), r.y(), r.width(), r.height()});
    }
    const QString json = QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
    if (m_sent.value(screen) == json) {
        return;
    }
    m_sent.insert(screen, json);
    tell(QStringLiteral("Buttons"), {screen, json});
}

void Springs::hold(const QString &panel, qreal offset)
{
    tell(QStringLiteral("Hold"), {panel, double(offset)});
}

void Springs::letGo(const QString &panel, qreal velocity, bool away)
{
    tell(QStringLiteral("LetGo"), {panel, double(velocity), away});
}
