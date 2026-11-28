#include "core/CronSchedule.h"

#include <QLocale>
#include <QStringList>
#include <QTimeZone>

namespace {

const char *const kMonths[] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec", nullptr};
const char *const kDays[] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat", nullptr};

QString dayName(int dow) // 0 = Sunday
{
    static const char *const names[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    return QLatin1String(names[dow % 7]);
}

QString monthName(int m) // 1-based
{
    static const char *const names[] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
    return QLatin1String(names[(m - 1) % 12]);
}

QString ordinal(int n)
{
    const int mod100 = n % 100;
    const char *suffix = (mod100 >= 11 && mod100 <= 13) ? "th"
        : n % 10 == 1                                     ? "st"
        : n % 10 == 2                                     ? "nd"
        : n % 10 == 3                                     ? "rd"
                                                          : "th";
    return QString::number(n) + QLatin1String(suffix);
}

QList<int> bits(const std::bitset<64> &b, int min, int max)
{
    QList<int> out;
    for (int i = min; i <= max; ++i) {
        if (b.test(size_t(i)))
            out << i;
    }
    return out;
}

// "*/15" -> 15 when the field is exactly a step over its whole range.
int stepOf(const QString &field)
{
    if (!field.startsWith(QLatin1String("*/")))
        return 0;
    bool ok = false;
    const int s = field.mid(2).toInt(&ok);
    return ok ? s : 0;
}

QString joinWords(const QStringList &items)
{
    if (items.size() <= 1)
        return items.value(0);
    return QStringList(items.mid(0, items.size() - 1)).join(QStringLiteral(", ")) + QStringLiteral(" and ") + items.last();
}

} // namespace

QString CronSchedule::expandShortcut(const QString &s)
{
    const QString l = s.trimmed().toLower();
    if (l == QLatin1String("@yearly") || l == QLatin1String("@annually"))
        return QStringLiteral("0 0 1 1 *");
    if (l == QLatin1String("@monthly"))
        return QStringLiteral("0 0 1 * *");
    if (l == QLatin1String("@weekly"))
        return QStringLiteral("0 0 * * 0");
    if (l == QLatin1String("@daily") || l == QLatin1String("@midnight"))
        return QStringLiteral("0 0 * * *");
    if (l == QLatin1String("@hourly"))
        return QStringLiteral("0 * * * *");
    return QString();
}

bool CronSchedule::parseField(const QString &text, int min, int max, const char *const *names, int nameOffset,
                              std::bitset<64> *out, QString *error, const char *what)
{
    const auto value = [&](QString v, int *result) {
        v = v.trimmed().toLower();
        if (names) {
            for (int i = 0; names[i]; ++i) {
                if (v == QLatin1String(names[i])) {
                    *result = i + nameOffset;
                    return true;
                }
            }
        }
        bool ok = false;
        *result = v.toInt(&ok);
        return ok;
    };
    out->reset();
    for (const QString &part : text.split(u',')) {
        if (part.isEmpty()) {
            if (error)
                *error = QStringLiteral("empty item in the %1 field").arg(QLatin1String(what));
            return false;
        }
        QString range = part;
        int step = 1;
        const qsizetype slash = part.indexOf(u'/');
        if (slash >= 0) {
            bool ok = false;
            step = part.mid(slash + 1).toInt(&ok);
            if (!ok || step < 1) {
                if (error)
                    *error = QStringLiteral("bad step \"%1\" in the %2 field").arg(part, QLatin1String(what));
                return false;
            }
            range = part.left(slash);
        }
        int lo = min, hi = max;
        if (range != QLatin1String("*")) {
            const qsizetype dash = range.indexOf(u'-');
            if (dash > 0) {
                if (!value(range.left(dash), &lo) || !value(range.mid(dash + 1), &hi)) {
                    if (error)
                        *error = QStringLiteral("\"%1\" is not a range in the %2 field").arg(range, QLatin1String(what));
                    return false;
                }
            } else {
                if (!value(range, &lo)) {
                    if (error)
                        *error = QStringLiteral("\"%1\" is not a value of the %2 field").arg(range, QLatin1String(what));
                    return false;
                }
                hi = slash >= 0 ? max : lo; // "5/10" is 5, 15, 25, ...
            }
        }
        // Day of week: 7 is Sunday too.
        const int top = (max == 6 && hi == 7) ? 7 : max;
        if (lo < min || hi > top || lo > hi) {
            if (error)
                *error = QStringLiteral("%1 is outside %2-%3 in the %4 field")
                             .arg(range).arg(min).arg(max).arg(QLatin1String(what));
            return false;
        }
        for (int v = lo; v <= hi; v += step)
            out->set(size_t(v == 7 && max == 6 ? 0 : v));
    }
    return true;
}

bool CronSchedule::parse(const QString &expressionIn, QString *error)
{
    m_valid = false;
    m_reboot = false;
    m_expression = expressionIn.simplified();
    QString expr = m_expression;
    if (expr.startsWith(u'@')) {
        if (expr.compare(QLatin1String("@reboot"), Qt::CaseInsensitive) == 0) {
            m_reboot = true;
            m_valid = true;
            return true;
        }
        expr = expandShortcut(expr);
        if (expr.isEmpty()) {
            if (error)
                *error = QStringLiteral("unknown shortcut %1").arg(m_expression);
            return false;
        }
    }
    const QStringList f = expr.split(u' ', Qt::SkipEmptyParts);
    if (f.size() != 5) {
        if (error)
            *error = QStringLiteral("five fields are needed: minute hour day month weekday");
        return false;
    }
    for (int i = 0; i < 5; ++i)
        m_fields[i] = f.at(i);
    if (!parseField(f.at(0), 0, 59, nullptr, 0, &m_minutes, error, "minute")
        || !parseField(f.at(1), 0, 23, nullptr, 0, &m_hours, error, "hour")
        || !parseField(f.at(2), 1, 31, nullptr, 0, &m_dom, error, "day of month")
        || !parseField(f.at(3), 1, 12, kMonths, 1, &m_months, error, "month")
        || !parseField(f.at(4), 0, 6, kDays, 0, &m_dow, error, "weekday"))
        return false;
    m_domStar = f.at(2).startsWith(u'*');
    m_dowStar = f.at(4).startsWith(u'*');
    m_valid = true;
    return true;
}

bool CronSchedule::dayMatches(const QDate &d) const
{
    if (!m_months.test(size_t(d.month())))
        return false;
    const bool dom = m_dom.test(size_t(d.day()));
    const bool dow = m_dow.test(size_t(d.dayOfWeek() % 7)); // Qt: Monday 1 .. Sunday 7
    if (m_domStar && m_dowStar)
        return true;
    if (m_domStar)
        return dow;
    if (m_dowStar)
        return dom;
    return dom || dow;
}

QDateTime CronSchedule::next(const QDateTime &after) const
{
    if (!m_valid || m_reboot)
        return {};
    QDateTime t = after.addSecs(60 - after.time().second());
    t.setTime(QTime(t.time().hour(), t.time().minute()));
    // Day by day, then the hours and minutes of a matching day: at most a few
    // years of days, which also ends "31 2 *"-style schedules that never run.
    QDate day = t.date();
    for (int i = 0; i < 366 * 5; ++i, day = day.addDays(1)) {
        if (!dayMatches(day))
            continue;
        const int startHour = day == t.date() ? t.time().hour() : 0;
        for (int h = startHour; h < 24; ++h) {
            if (!m_hours.test(size_t(h)))
                continue;
            const int startMinute = (day == t.date() && h == t.time().hour()) ? t.time().minute() : 0;
            for (int m = startMinute; m < 60; ++m) {
                if (!m_minutes.test(size_t(m)))
                    continue;
                const QDateTime candidate(day, QTime(h, m), after.timeZone());
                // A local time the clock skips in spring comes back from Qt as
                // the time after the gap (02:30 -> 03:30); cron, too, runs
                // what fell into the skipped hour right after the change.
                if (candidate.isValid() && candidate > after)
                    return candidate;
            }
        }
    }
    return {};
}

QList<QDateTime> CronSchedule::nextRuns(const QDateTime &after, int count) const
{
    QList<QDateTime> out;
    QDateTime t = after;
    for (int i = 0; i < count; ++i) {
        t = next(t);
        if (!t.isValid())
            break;
        out << t;
    }
    return out;
}

QString CronSchedule::describe() const
{
    if (!m_valid)
        return QString();
    if (m_reboot)
        return QStringLiteral("At boot");

    const QList<int> minutes = bits(m_minutes, 0, 59), hours = bits(m_hours, 0, 23);
    const bool everyMinute = minutes.size() == 60, everyHour = hours.size() == 24;
    const int minuteStep = stepOf(m_fields[0]), hourStep = stepOf(m_fields[1]);

    // The time of day.
    QString when;
    if (everyMinute && everyHour)
        when = QStringLiteral("Every minute");
    else if (minuteStep > 1 && everyHour)
        when = QStringLiteral("Every %1 minutes").arg(minuteStep);
    else if (minutes.size() == 1 && everyHour)
        when = minutes.first() == 0 ? QStringLiteral("Every hour") : QStringLiteral("Every hour at minute %1").arg(minutes.first());
    else if (minutes.size() == 1 && hourStep > 1)
        when = QStringLiteral("Every %1 hours at minute %2").arg(hourStep).arg(minutes.first());
    else if (minutes.size() * hours.size() <= 6) {
        QStringList times;
        for (int h : hours) {
            for (int m : minutes)
                times << QStringLiteral("%1:%2").arg(h, 2, 10, QLatin1Char('0')).arg(m, 2, 10, QLatin1Char('0'));
        }
        when = QStringLiteral("At %1").arg(joinWords(times));
    } else if (everyMinute) {
        QStringList hs;
        for (int h : hours)
            hs << QString::number(h);
        when = QStringLiteral("Every minute during hour %1").arg(joinWords(hs));
    } else {
        when = QStringLiteral("At minute %1 past hour %2").arg(m_fields[0], m_fields[1]);
    }

    // The days.
    QString days;
    const QList<int> dom = bits(m_dom, 1, 31), dow = bits(m_dow, 0, 6), months = bits(m_months, 1, 12);
    QStringList parts;
    if (!m_dowStar) {
        if (dow == QList<int>{1, 2, 3, 4, 5})
            parts << QStringLiteral("on weekdays");
        else if (dow == QList<int>{0, 6})
            parts << QStringLiteral("on weekends");
        else {
            QStringList names;
            for (int d : dow)
                names << dayName(d);
            parts << QStringLiteral("on %1").arg(joinWords(names));
        }
    }
    if (!m_domStar) {
        QStringList ds;
        for (int d : dom)
            ds << ordinal(d);
        const QString domText = QStringLiteral("on the %1").arg(dom.size() <= 4 ? joinWords(ds) : m_fields[2]);
        parts << (m_dowStar ? domText : QStringLiteral("or %1").arg(domText));
    }
    if (months.size() != 12) {
        QStringList ms;
        for (int m : months)
            ms << monthName(m);
        parts << QStringLiteral("in %1").arg(joinWords(ms));
    }
    if (parts.isEmpty())
        days = (everyHour || minuteStep > 1 || hourStep > 1) ? QString() : QStringLiteral("every day");
    else
        days = parts.join(u' ');

    if (days.isEmpty())
        return when;
    if (when.startsWith(QLatin1String("At ")) && days == QLatin1String("every day"))
        return QStringLiteral("Every day at %1").arg(when.mid(3));
    return when + u' ' + days;
}
