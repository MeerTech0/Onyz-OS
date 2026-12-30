#include "dnsquery.h"

#include <QPointer>
#include <QUrl>

#include <algorithm>
#include <thread>
#include <utility>
#include <vector>

#include <arpa/nameser.h>
#include <netdb.h>
#include <resolv.h>

namespace
{
using DnsQuery::Answer;

QString textOf(const ns_rr &record)
{
    // One record comes in pieces of up to 255 bytes, each after its length.
    const unsigned char *at = ns_rr_rdata(record);
    const unsigned char *end = at + ns_rr_rdlen(record);
    QByteArray text;
    while (at < end) {
        const int size = std::min<int>(*at, int(end - at - 1));
        text.append(reinterpret_cast<const char *>(at + 1), size);
        at += 1 + size;
    }
    return QString::fromUtf8(text);
}

Answer ask(const QByteArray &name, ns_type type, QStringList *found)
{
    struct __res_state state = {};
    if (res_ninit(&state) != 0) {
        return Answer::None;
    }
    // Two tries of two seconds: nothing asked here is worth the usual ten.
    state.retrans = 2;
    state.retry = 2;
    QByteArray answer(NS_MAXMSG, Qt::Uninitialized);
    auto *bytes = reinterpret_cast<unsigned char *>(answer.data());
    const int length = res_nquery(&state, name.constData(), ns_c_in, type, bytes, int(answer.size()));
    const int why = state.res_h_errno;
    res_nclose(&state);
    if (length < 0) {
        return why == HOST_NOT_FOUND || why == NO_DATA ? Answer::Missing : Answer::None;
    }
    ns_msg message;
    if (ns_initparse(bytes, std::min(length, int(answer.size())), &message) != 0) {
        return Answer::None;
    }
    std::vector<std::pair<int, QString>> records;
    for (int i = 0; i < ns_msg_count(message, ns_s_an); ++i) {
        ns_rr record;
        if (ns_parserr(&message, ns_s_an, i, &record) != 0) {
            break;
        }
        if (ns_rr_type(record) != type) {
            continue;
        }
        if (type == ns_t_txt) {
            records.emplace_back(0, textOf(record));
        } else if (ns_rr_rdlen(record) > 2) {
            const unsigned char *data = ns_rr_rdata(record);
            char host[NS_MAXDNAME];
            if (ns_name_uncompress(ns_msg_base(message), ns_msg_end(message), data + 2, host, sizeof host) >= 0) {
                records.emplace_back(ns_get16(data), QString::fromLatin1(host));
            }
        }
    }
    std::stable_sort(records.begin(), records.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &record : records) {
        found->append(record.second);
    }
    return Answer::Found;
}

void start(const QString &name, ns_type type, QObject *context, DnsQuery::Done done)
{
    // A name with a label over 63 letters has no ASCII form; ask for nothing.
    const QByteArray ascii = QUrl::toAce(name);
    QPointer<QObject> self(context);
    // Never deleted, so an answer that comes as the program ends has
    // somewhere to go.
    static auto *home = new QObject;
    std::thread([ascii, type, self, done = std::move(done), to = home]() mutable {
        QStringList found;
        const Answer answer = ascii.isEmpty() ? Answer::Missing : ask(ascii, type, &found);
        QMetaObject::invokeMethod(to, [self = std::move(self), done = std::move(done), answer, found]() {
            if (self) {
                done(answer, found);
            }
        }, Qt::QueuedConnection);
    }).detach();
}
}

void DnsQuery::txt(const QString &name, QObject *context, Done done)
{
    start(name, ns_t_txt, context, std::move(done));
}

void DnsQuery::mx(const QString &name, QObject *context, Done done)
{
    start(name, ns_t_mx, context, std::move(done));
}
