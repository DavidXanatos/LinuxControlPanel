#pragma once

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

//
// What to read from the journal: a view (a tree node) plus the user's filter,
// turned into journalctl arguments by toArgs().
//
// journalctl's own matching: FIELD=value terms on DIFFERENT fields are ANDed,
// on the SAME field ORed, and "+" separates alternatives. So a view is a list
// of alternatives (each a list of terms), and every filter term -- level,
// source, unit -- is added to each alternative, which keeps
// "(kernel OR pid 1) AND level error" what it says.
//
struct JournalQuery
{
    QList<QStringList> alternatives; // the view's matches; empty = everything
    QSet<int> viewPriorities;        // the view's own levels ("Errors and Warnings"); empty = all
    QString bootId;                  // "" = all boots, "0" = the current one, else a boot id
    QSet<int> priorities;            // the filter's levels; empty = all. Intersected with viewPriorities
    QStringList identifiers;         // SYSLOG_IDENTIFIER values (ORed); empty = all
    QStringList units;               // _SYSTEMD_UNIT values (ORed); empty = all
    QDateTime since, until;          // invalid = open
    QString text;                    // literal text the message must contain (case-insensitive)

    /// The arguments for one page of the newest entries, newest first, or --
    /// with \a afterCursor -- the page older than that entry.
    QStringList pageArgs(int count, const QString &afterCursor = QString()) const;
    /// The arguments for following new entries as they are written.
    QStringList followArgs() const;

    /// Whether the user's filter (not the view) restricts anything.
    bool hasFilter() const;
    /// The filter part, for "Save as custom view" and the settings.
    QVariantMap filterToMap() const;
    void filterFromMap(const QVariantMap &map);
    void clearFilter();

private:
    QStringList commonArgs() const;
};
