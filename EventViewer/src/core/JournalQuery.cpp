#include "core/JournalQuery.h"

#include <QRegularExpression>

#include <algorithm>

namespace {
const QString kTimeFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss");
}

QStringList JournalQuery::commonArgs() const
{
    QStringList args{QStringLiteral("--no-pager"), QStringLiteral("--output=json"),
                     QStringLiteral("--quiet")};
    if (bootId == QLatin1String("0"))
        args << QStringLiteral("--boot");
    else if (!bootId.isEmpty())
        args << QStringLiteral("--boot=") + bootId;
    if (since.isValid())
        args << QStringLiteral("--since=") + since.toString(kTimeFormat);
    if (until.isValid())
        args << QStringLiteral("--until=") + until.toString(kTimeFormat);
    if (!text.trimmed().isEmpty()) {
        // --grep takes a regular expression; the box takes text.
        args << QStringLiteral("--grep=") + QRegularExpression::escape(text.trimmed())
             << QStringLiteral("--case-sensitive=false");
    }

    // The filter's terms, added to every alternative of the view.
    QStringList extra;
    // The view's levels and the filter's: both must hold, so the intersection
    // (two PRIORITY terms would be ORed by journalctl). Nothing in common:
    // a priority no entry has, so the view is empty -- as it should be.
    QSet<int> effective = priorities;
    if (!viewPriorities.isEmpty())
        effective = priorities.isEmpty() ? viewPriorities : (priorities & viewPriorities);
    QList<int> prios(effective.cbegin(), effective.cend());
    std::sort(prios.begin(), prios.end());
    for (int p : prios)
        extra << QStringLiteral("PRIORITY=") + QString::number(p);
    if (prios.isEmpty() && !viewPriorities.isEmpty() && !priorities.isEmpty())
        extra << QStringLiteral("PRIORITY=99");
    for (const QString &id : identifiers)
        extra << QStringLiteral("SYSLOG_IDENTIFIER=") + id;
    for (const QString &u : units)
        extra << QStringLiteral("_SYSTEMD_UNIT=") + u;

    const QList<QStringList> alts = alternatives.isEmpty() ? QList<QStringList>{QStringList()} : alternatives;
    bool first = true;
    for (const QStringList &alt : alts) {
        const QStringList terms = alt + extra;
        if (terms.isEmpty())
            continue;
        if (!first)
            args << QStringLiteral("+");
        args << terms;
        first = false;
    }
    return args;
}

QStringList JournalQuery::pageArgs(int count, const QString &afterCursor) const
{
    QStringList args = commonArgs();
    // Newest first; "after" a cursor in reverse order is the next OLDER entry.
    args << QStringLiteral("--reverse") << QStringLiteral("--lines=") + QString::number(count);
    if (!afterCursor.isEmpty())
        args << QStringLiteral("--after-cursor=") + afterCursor;
    return args;
}

QStringList JournalQuery::followArgs() const
{
    QStringList args = commonArgs();
    args << QStringLiteral("--follow") << QStringLiteral("--lines=0");
    return args;
}

bool JournalQuery::hasFilter() const
{
    return !priorities.isEmpty() || !identifiers.isEmpty() || !units.isEmpty() || since.isValid()
        || until.isValid() || !text.trimmed().isEmpty();
}

QVariantMap JournalQuery::filterToMap() const
{
    QVariantMap m;
    QVariantList prios;
    for (int p : priorities)
        prios << p;
    m.insert(QStringLiteral("priorities"), prios);
    m.insert(QStringLiteral("identifiers"), identifiers);
    m.insert(QStringLiteral("units"), units);
    m.insert(QStringLiteral("since"), since);
    m.insert(QStringLiteral("until"), until);
    m.insert(QStringLiteral("text"), text);
    m.insert(QStringLiteral("boot"), bootId);
    QVariantList alts;
    for (const QStringList &a : alternatives)
        alts << a;
    m.insert(QStringLiteral("alternatives"), alts);
    QVariantList viewPrios;
    for (int p : viewPriorities)
        viewPrios << p;
    m.insert(QStringLiteral("viewPriorities"), viewPrios);
    return m;
}

void JournalQuery::filterFromMap(const QVariantMap &m)
{
    priorities.clear();
    for (const QVariant &p : m.value(QStringLiteral("priorities")).toList())
        priorities.insert(p.toInt());
    identifiers = m.value(QStringLiteral("identifiers")).toStringList();
    units = m.value(QStringLiteral("units")).toStringList();
    since = m.value(QStringLiteral("since")).toDateTime();
    until = m.value(QStringLiteral("until")).toDateTime();
    text = m.value(QStringLiteral("text")).toString();
    bootId = m.value(QStringLiteral("boot")).toString();
    alternatives.clear();
    for (const QVariant &a : m.value(QStringLiteral("alternatives")).toList())
        alternatives << a.toStringList();
    viewPriorities.clear();
    for (const QVariant &p : m.value(QStringLiteral("viewPriorities")).toList())
        viewPriorities.insert(p.toInt());
}

void JournalQuery::clearFilter()
{
    priorities.clear();
    identifiers.clear();
    units.clear();
    since = until = QDateTime();
    text.clear();
}
