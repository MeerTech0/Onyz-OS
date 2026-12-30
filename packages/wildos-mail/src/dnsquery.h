#pragma once

#include <QObject>
#include <QStringList>

#include <functional>

// DNS questions that never keep the program from ending. QDnsLookup's worker
// waits for the window's thread to take its answer, and the program waits for
// that worker as it ends: with a question still out, the two waited for each
// other and Mail never went away. Nobody waits for these.
namespace DnsQuery
{
enum class Answer { Found, Missing, None };
using Done = std::function<void(Answer, const QStringList &)>;

// Text records, each in one piece.
void txt(const QString &name, QObject *context, Done done);
// Mail servers, the preferred one first, without the final dot.
void mx(const QString &name, QObject *context, Done done);
}
