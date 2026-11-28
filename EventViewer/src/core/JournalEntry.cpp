#include "core/JournalEntry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

namespace {

// A journal field value: a string, or -- for data that is not valid UTF-8 --
// an array of byte values, or null when the field repeats with binary parts.
QString fieldValue(const QJsonValue &v)
{
    if (v.isString())
        return v.toString();
    if (v.isArray()) {
        const QJsonArray a = v.toArray();
        // A field that occurs more than once comes as an array of its values.
        if (!a.isEmpty() && !a.first().isDouble()) {
            QStringList parts;
            for (const QJsonValue &part : a)
                parts << fieldValue(part);
            return parts.join(u'\n');
        }
        QByteArray bytes;
        bytes.reserve(a.size());
        for (const QJsonValue &b : a)
            bytes.append(char(b.toInt()));
        return QString::fromUtf8(bytes);
    }
    if (v.isDouble())
        return QString::number(v.toDouble(), 'g', 17);
    return QString();
}

} // namespace

JournalEntry JournalEntry::fromJson(const QByteArray &line)
{
    JournalEntry e;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return e;
    const QJsonObject o = doc.object();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it)
        e.fields.insert(it.key(), fieldValue(it.value()));

    e.cursor = e.fields.value(QStringLiteral("__CURSOR"));
    e.realtimeUsec = e.fields.value(QStringLiteral("__REALTIME_TIMESTAMP")).toLongLong();
    bool ok = false;
    const int prio = e.fields.value(QStringLiteral("PRIORITY")).toInt(&ok);
    e.priority = ok && prio >= 0 && prio <= 7 ? prio : 6; // no PRIORITY: "info", as journald assumes
    e.message = e.fields.value(QStringLiteral("MESSAGE"));

    e.source = e.fields.value(QStringLiteral("SYSLOG_IDENTIFIER"));
    if (e.source.isEmpty())
        e.source = e.fields.value(QStringLiteral("_COMM"));
    if (e.source.isEmpty() && e.fields.value(QStringLiteral("_TRANSPORT")) == QLatin1String("kernel"))
        e.source = QStringLiteral("kernel");

    e.unit = e.fields.value(QStringLiteral("_SYSTEMD_UNIT"));
    if (e.unit.isEmpty())
        e.unit = e.fields.value(QStringLiteral("_SYSTEMD_USER_UNIT"));
    e.pid = e.fields.value(QStringLiteral("_PID"));
    if (e.pid.isEmpty())
        e.pid = e.fields.value(QStringLiteral("SYSLOG_PID"));
    e.bootId = e.fields.value(QStringLiteral("_BOOT_ID"));
    return e;
}

QDateTime JournalEntry::time() const
{
    return QDateTime::fromMSecsSinceEpoch(realtimeUsec / 1000);
}

QString JournalEntry::summary() const
{
    const qsizetype nl = message.indexOf(u'\n');
    return nl < 0 ? message : message.left(nl) + QStringLiteral(" …");
}

JournalEntry::Level JournalEntry::levelForPriority(int priority)
{
    // emerg, alert, crit -> Critical; err -> Error; warning -> Warning;
    // notice, info -> Information; debug -> Verbose (Event Viewer's names).
    if (priority <= 2)
        return Level::Critical;
    if (priority == 3)
        return Level::Error;
    if (priority == 4)
        return Level::Warning;
    if (priority <= 6)
        return Level::Information;
    return Level::Verbose;
}

QString JournalEntry::levelName(Level level)
{
    switch (level) {
    case Level::Critical:    return QStringLiteral("Critical");
    case Level::Error:       return QStringLiteral("Error");
    case Level::Warning:     return QStringLiteral("Warning");
    case Level::Information: return QStringLiteral("Information");
    case Level::Verbose:     return QStringLiteral("Verbose");
    }
    return QString();
}

QString JournalEntry::priorityName(int priority)
{
    static const char *const names[] = {"emerg", "alert", "crit", "err", "warning", "notice", "info", "debug"};
    return priority >= 0 && priority <= 7 ? QLatin1String(names[priority]) : QString::number(priority);
}
