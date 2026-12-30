#include "hotspotplan.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace HotspotPlan
{

Radio parseRadio(const QString &text)
{
    static const QRegularExpression frequency(QStringLiteral("^\\s*\\* (\\d+)(?:\\.\\d+)? MHz \\[\\d+\\](.*)$"));
    static const QRegularExpression group(QStringLiteral("#\\{ ([^}]*?) \\} <= (\\d+)"));
    static const QRegularExpression total(QStringLiteral("total <= (\\d+)"));
    static const QRegularExpression channels(QStringLiteral("#channels <= (\\d+)"));

    Radio radio;
    QStringList combinations;
    enum { Elsewhere, Modes, Combinations } section = Elsewhere;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const QString words = line.trimmed();
        if (words == QLatin1String("Supported interface modes:")) {
            section = Modes;
            continue;
        }
        if (words == QLatin1String("valid interface combinations:")) {
            section = Combinations;
            continue;
        }
        if (section == Modes) {
            if (words.startsWith(QLatin1Char('*'))) {
                radio.ap = radio.ap || words == QLatin1String("* AP");
                continue;
            }
            section = Elsewhere;
        } else if (section == Combinations) {
            // One combination can run over several lines.
            if (words.startsWith(QLatin1String("* "))) {
                combinations.append(words);
                continue;
            }
            if (!combinations.isEmpty() && (words.contains(QLatin1String("#{")) || words.startsWith(QLatin1String("total <="))
                                            || words.startsWith(QLatin1String("#channels")))) {
                combinations.last() += QLatin1Char(' ') + words;
                continue;
            }
            section = Elsewhere;
        }
        const QRegularExpressionMatch m = frequency.match(line);
        if (m.hasMatch()) {
            const QString limits = m.captured(2);
            if (!limits.contains(QLatin1String("disabled")) && !limits.contains(QLatin1String("no IR")) && !limits.contains(QLatin1String("radar"))) {
                radio.frequencies.append(m.captured(1).toInt());
            }
        }
    }

    for (const QString &combination : std::as_const(combinations)) {
        // The joined network and the access point each need a place: in two
        // groups, or in one that holds at least two.
        bool station = false;
        bool ap = false;
        bool both = false;
        auto it = group.globalMatch(combination);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QStringList modes = m.captured(1).split(QLatin1String(", "));
            const int limit = m.captured(2).toInt();
            const bool s = modes.contains(QLatin1String("managed"));
            const bool a = modes.contains(QLatin1String("AP"));
            if (s && a) {
                both = both || limit >= 2 || station || ap;
            }
            both = both || (s && ap) || (a && station);
            station = station || s;
            ap = ap || a;
        }
        if (both && total.match(combination).captured(1).toInt() >= 2) {
            radio.channels = std::max(radio.channels, channels.match(combination).captured(1).toInt());
        }
    }
    return radio;
}

int stationCount(const QString &text)
{
    int count = 0;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        count += line.startsWith(QLatin1String("Station ")) ? 1 : 0;
    }
    return count;
}

QString bandOf(int frequency)
{
    // 6 GHz (from 5955) takes only WPA3, which many devices lack.
    return frequency >= 2400 && frequency < 2500 ? QStringLiteral("bg") : frequency >= 5150 && frequency < 5900 ? QStringLiteral("a") : QString();
}

int channelOf(int frequency)
{
    return frequency == 2484 ? 14 : frequency < 2500 ? (frequency - 2407) / 5 : (frequency - 5000) / 5;
}

QStringList bands(const Radio &radio)
{
    QStringList list;
    for (const QString &band : {QStringLiteral("bg"), QStringLiteral("a")}) {
        if (std::any_of(radio.frequencies.cbegin(), radio.frequencies.cend(), [&](int f) { return bandOf(f) == band; })) {
            list.append(band);
        }
    }
    return list;
}

namespace
{
void chooseBand(Plan &plan, const Radio &radio, const QString &wanted)
{
    const QStringList possible = bands(radio);
    // 2.4 GHz reaches further and every device has it.
    plan.band = possible.contains(wanted) ? wanted : possible.value(0);
    if (plan.band == QLatin1String("a")) {
        for (const int f : radio.frequencies) {
            if (bandOf(f) == plan.band) {
                plan.channel = channelOf(f);
                break;
            }
        }
    }
}

// Alongside the network the card is on, where it can be done.
bool besideNetwork(Plan &plan, const Card &card, const QString &wanted)
{
    if (card.radio.channels < 1 || card.frequency <= 0) {
        return false;
    }
    const QString here = bandOf(card.frequency);
    const bool allowed = !here.isEmpty() && card.radio.frequencies.contains(card.frequency);
    // Staying on the network's own channel saves the card from hopping.
    if (allowed && (card.radio.channels == 1 || wanted == here || !bands(card.radio).contains(wanted))) {
        plan.band = here;
        plan.channel = channelOf(card.frequency);
        plan.follows = card.radio.channels == 1;
        return true;
    }
    if (card.radio.channels == 1) {
        return false;
    }
    chooseBand(plan, card.radio, wanted);
    return true;
}
}

Plan make(const QList<Card> &cards, bool wifiOn, bool otherUplink, const QString &wanted)
{
    Plan plan;
    const auto refuse = [](const char *reason) {
        Plan no;
        no.reason = QLatin1String(reason);
        return no;
    };
    if (cards.isEmpty()) {
        return refuse("no-wifi");
    }
    const auto capable = [](const Card &c) { return c.radio.ap && !bands(c.radio).isEmpty(); };
    // Regulation can leave a card with no channel to start on, which only
    // shows once Wi-Fi is on, so that is asked for first.
    if (std::none_of(cards.cbegin(), cards.cend(), [](const Card &c) { return c.radio.ap; })) {
        return refuse("no-ap");
    }
    if (!wifiOn) {
        return refuse("wifi-off");
    }
    if (std::none_of(cards.cbegin(), cards.cend(), capable)) {
        return refuse("no-ap");
    }
    if (!otherUplink && std::none_of(cards.cbegin(), cards.cend(), [](const Card &c) { return c.uplink; })) {
        return refuse("no-internet");
    }
    for (int i = 0; i < cards.size(); ++i) {
        if (capable(cards.at(i)) && !cards.at(i).inUse) {
            plan.card = i;
            chooseBand(plan, cards.at(i).radio, wanted);
            return plan;
        }
    }
    for (int i = 0; i < cards.size(); ++i) {
        if (capable(cards.at(i)) && besideNetwork(plan, cards.at(i), wanted)) {
            plan.card = i;
            plan.beside = true;
            return plan;
        }
    }
    for (int i = 0; i < cards.size(); ++i) {
        const bool elsewhere = otherUplink
            || std::any_of(cards.cbegin(), cards.cend(), [&](const Card &c) { return c.uplink && c.interface != cards.at(i).interface; });
        if (capable(cards.at(i)) && elsewhere) {
            plan.card = i;
            plan.leaves = cards.at(i).network;
            chooseBand(plan, cards.at(i).radio, wanted);
            return plan;
        }
    }
    return refuse("own-wifi");
}

QString newPassword()
{
    static const QString letters = QStringLiteral("bcdfghjkmnpqrstvwxz23456789");
    QString password;
    for (int i = 0; i < 12; ++i) {
        if (i > 0 && i % 4 == 0) {
            password += QLatin1Char('-');
        }
        password += letters.at(QRandomGenerator::system()->bounded(int(letters.size())));
    }
    return password;
}

QString fitName(const QString &name)
{
    QString fitted = name.trimmed();
    while (fitted.toUtf8().size() > 32) {
        fitted.chop(fitted.size() > 1 && fitted.back().isLowSurrogate() ? 2 : 1);
    }
    return fitted.trimmed();
}

bool nameFits(const QString &name)
{
    const qsizetype bytes = name.toUtf8().size();
    return bytes >= 1 && bytes <= 32 && std::all_of(name.cbegin(), name.cend(), [](QChar c) { return c.unicode() >= 0x20 && c.unicode() != 0x7f; });
}

bool passwordFits(const QString &password)
{
    return password.size() >= 8 && password.size() <= 63
        && std::all_of(password.cbegin(), password.cend(), [](QChar c) { return c.unicode() >= 0x20 && c.unicode() < 0x7f; });
}

}
