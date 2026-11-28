#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

//
// One systemd journal entry, as `journalctl -o json` writes it: every field as
// a string (binary values -- arrays of bytes in the JSON -- decoded as UTF-8,
// with replacement characters where they are not). The handful of fields the
// views show are pulled out once, at parse time.
//
struct JournalEntry
{
    // Event Viewer's levels, from syslog's eight priorities.
    enum class Level { Critical, Error, Warning, Information, Verbose };

    QMap<QString, QString> fields; // every field, sorted by name
    int priority = 6;              // syslog priority 0 (emerg) .. 7 (debug)
    qint64 realtimeUsec = 0;       // __REALTIME_TIMESTAMP
    QString cursor;                // __CURSOR, for paging and as the identity
    QString message;               // MESSAGE, in full
    QString source;                // SYSLOG_IDENTIFIER, else _COMM, else "kernel"
    QString unit;                  // _SYSTEMD_UNIT (or _SYSTEMD_USER_UNIT)
    QString pid;                   // _PID (or SYSLOG_PID)
    QString bootId;                // _BOOT_ID

    /// Parses one JSON line. Returns an entry with an empty cursor when the
    /// line is not a journal entry.
    static JournalEntry fromJson(const QByteArray &line);

    Level level() const { return levelForPriority(priority); }
    QDateTime time() const;
    /// The first line of the message, for the table.
    QString summary() const;

    static Level levelForPriority(int priority);
    static QString levelName(Level level);
    static QString priorityName(int priority); // "err", "warning", ... as syslog names them
};

using JournalEntries = QList<JournalEntry>;
