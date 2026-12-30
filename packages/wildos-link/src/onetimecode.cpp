#include "onetimecode.h"

#include <QRegularExpression>

QString OneTimeCode::find(const QString &text)
{
    // The number nearest to one of the words phones mark such a text by is
    // the code, not the year, the price or the phone number beside it.
    static const QRegularExpression words(QStringLiteral("\\b(code|passcode|otp|pin|verification|verify|one[- ]time|2fa|login|sign[- ]in|security)\\b"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression numbers(
        QStringLiteral("(?<![\\d+.,:/£$€])(?:\\d{3}[ -]\\d{3}|\\d{4,8})(?![\\d/:]|[.,]\\d|[ -]\\d)"));

    QString best;
    qsizetype bestAway = -1;
    for (auto n = numbers.globalMatch(text); n.hasNext();) {
        const auto number = n.next();
        for (auto w = words.globalMatch(text); w.hasNext();) {
            const auto word = w.next();
            const qsizetype away = word.capturedStart() < number.capturedStart() ? number.capturedStart() - word.capturedEnd()
                                                                                : word.capturedStart() - number.capturedEnd();
            if (bestAway < 0 || away < bestAway) {
                bestAway = away;
                best = number.captured();
            }
        }
    }
    static const QRegularExpression gap(QStringLiteral("[ -]"));
    return best.remove(gap);
}
