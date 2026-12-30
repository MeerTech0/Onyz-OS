#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace Screens
{
// The screens that are on, from kscreen-doctor -j. Qt rounds a screen's scale
// up to a whole number here, so a 3840 x 2160 screen at 175% came out as
// 4388 x 2468 at 200% (#624).
inline QStringList fromKscreen(const QByteArray &json)
{
    QStringList shown;
    const QJsonArray outputs = QJsonDocument::fromJson(json).object().value(QLatin1String("outputs")).toArray();
    for (const QJsonValue &value : outputs) {
        const QJsonObject output = value.toObject();
        if (!output.value(QLatin1String("connected")).toBool() || !output.value(QLatin1String("enabled")).toBool()) {
            continue;
        }
        const QString current = output.value(QLatin1String("currentModeId")).toString();
        for (const QJsonValue &m : output.value(QLatin1String("modes")).toArray()) {
            const QJsonObject mode = m.toObject();
            if (mode.value(QLatin1String("id")).toString() != current) {
                continue;
            }
            const QJsonObject size = mode.value(QLatin1String("size")).toObject();
            shown << QStringLiteral("%1 x %2 at %3%, %4 Hz (%5)")
                         .arg(size.value(QLatin1String("width")).toInt())
                         .arg(size.value(QLatin1String("height")).toInt())
                         .arg(qRound(output.value(QLatin1String("scale")).toDouble(1) * 100))
                         .arg(qRound(mode.value(QLatin1String("refreshRate")).toDouble()))
                         .arg(output.value(QLatin1String("name")).toString());
            break;
        }
    }
    return shown;
}
}
