#pragma once

#include <QRegularExpression>
#include <QString>

// What Mail works out from a message's markup before it is shown.
namespace MailMarkup
{
// litehtml knows the words bold and normal, but reads the numbers 600 and
// 700, which most senders write, as normal. Only inside tags and style
// sheets, so a message that talks about CSS keeps its words.
inline QString boldWeights(const QString &html)
{
    static const QRegularExpression markup(QStringLiteral(R"(<style\b.*?</style\s*>|<[a-z](?:"[^"]*"|'[^']*'|[^'">])*>)"),
                                           QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression weight(QStringLiteral(R"((\bfont-weight\s*:\s*|\bfont\s*:[^;"'{}<>]*?(?<![\w.#-]))[67]00(?![\w.%]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype copied = 0;
    for (auto it = markup.globalMatch(html); it.hasNext();) {
        const auto m = it.next();
        QString piece = m.captured(0);
        if (!piece.contains(QLatin1String("00"))) {
            continue;
        }
        piece.replace(weight, QStringLiteral("\\1bold"));
        out += QStringView(html).mid(copied, m.capturedStart() - copied);
        out += piece;
        copied = m.capturedEnd();
    }
    out += QStringView(html).mid(copied);
    return out;
}

// An address as it is written in HTML, as the address itself.
inline QString address(QString written)
{
    return written.replace(QLatin1String("&amp;"), QLatin1String("&"), Qt::CaseInsensitive);
}

// What gives a web picture away as a tracker: one or two pixels in size,
// hidden, or an address shaped like the open-tracking services'. A logo's
// line-height or min-height of 0 is neither its width nor its height.
inline bool trackerTag(const QString &tag, const QString &url)
{
    static const QRegularExpression tiny(QStringLiteral(R"(\s(width|height)\s*=\s*["']?[0-2](px)?["'\s>/])"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tinyStyle(QStringLiteral(R"((?<![\w-])(width|height)\s*:\s*[0-2]px|display\s*:\s*none|visibility\s*:\s*hidden)"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trackUrl(QStringLiteral(R"((/open(\.gif|\.php|\.aspx)?(\?|/|$)|/track(ing)?/|/pixel|/beacon|/wf/open|/e/o/|/o\.gif|mailtrack|list-manage\.com/track|/emimp/|/imp\?))"),
                                             QRegularExpression::CaseInsensitiveOption);
    return tiny.match(tag).hasMatch() || tinyStyle.match(tag).hasMatch() || trackUrl.match(url).hasMatch();
}
}
