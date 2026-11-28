#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

#include <bitset>

//
// A cron schedule: the five fields (minute hour day-of-month month
// day-of-week) or one of the @ shortcuts, as cron(8) reads them --
// "*", "5", "1-5", "*/15", "1-30/2", lists, and month/day names. Says in words
// what it means and when it runs next.
//
// One rule of cron's own: when both day fields are restricted, a day matches
// if EITHER does ("0 0 1 * 1" is the 1st of the month and every Monday).
//
class CronSchedule
{
public:
    CronSchedule() = default;
    /// Parses \a expression; false (and \a error) when it is not valid.
    bool parse(const QString &expression, QString *error = nullptr);

    bool isValid() const { return m_valid; }
    bool isReboot() const { return m_reboot; }
    QString expression() const { return m_expression; }

    /// "Every day at 03:15", "Every 15 minutes", "At boot", ...
    QString describe() const;
    /// The first run strictly after \a after; invalid for @reboot or never.
    QDateTime next(const QDateTime &after) const;
    QList<QDateTime> nextRuns(const QDateTime &after, int count) const;

    /// The five-field form a "@daily" stands for ("0 0 * * *").
    static QString expandShortcut(const QString &shortcut);

private:
    bool parseField(const QString &text, int min, int max, const char *const *names, int nameOffset,
                    std::bitset<64> *out, QString *error, const char *what);
    bool dayMatches(const QDate &d) const;

    bool m_valid = false;
    bool m_reboot = false;
    QString m_expression;
    std::bitset<64> m_minutes, m_hours, m_dom, m_months, m_dow;
    bool m_domStar = true, m_dowStar = true;
    QString m_fields[5];
};
