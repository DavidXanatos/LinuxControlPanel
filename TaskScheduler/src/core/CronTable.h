#pragma once

#include <QList>
#include <QString>
#include <QStringList>

//
// One crontab -- a user's (`crontab -l`) or a system file (/etc/crontab,
// /etc/cron.d/*, which carry a user field) -- kept as its lines, so a change
// touches only the line it is about: comments, variables and other entries
// stay as they were.
//
// Two conventions of this program, both plain comments to cron:
//   "#lcp-task: <name> | <description>"  on the line above an entry names it;
//   "#lcp-disabled# <entry>"            is an entry switched off (Disable).
//
class CronTable
{
public:
    struct Entry
    {
        int line = -1;          // index of the entry's own line
        QString schedule;       // "15 3 * * *" or "@daily"
        QString user;           // system files only
        QString command;
        bool enabled = true;
        QString name;           // from the #lcp-task line, else empty
        QString description;
        int nameLine = -1;      // that line, when there is one
    };

    CronTable() = default;
    CronTable(const QString &text, bool systemFormat);

    bool systemFormat() const { return m_system; }
    QList<Entry> entries() const;
    QString text() const;

    /// Adds an entry at the end (with its name line).
    void add(const Entry &e);
    /// Replaces the entry at \a line (and its name line) with \a e.
    bool replace(int line, const Entry &e);
    bool remove(int line);
    bool setEnabled(int line, bool enabled);

    /// The schedule part of an entry line, for both formats: five fields or
    /// one @word. Returns how many leading tokens are the schedule (0: none).
    static int scheduleTokens(const QStringList &tokens);

private:
    QString lineFor(const Entry &e) const;
    static QString nameLineFor(const Entry &e);
    bool parseEntry(const QString &line, Entry *e) const;

    QStringList m_lines;
    bool m_system = false;
};

namespace CronFiles {

/// The calling user's crontab, or \a user's as root. Empty when there is none.
QString readUserCrontab(const QString &user, QString *error);
/// Installs \a text as the crontab (crontab -), which checks it first.
bool writeUserCrontab(const QString &user, const QString &text, QString *error);
/// The users that have a crontab (root only: /var/spool/cron/crontabs).
QStringList usersWithCrontabs();

QString readFile(const QString &path, QString *error);
/// Atomically, keeping the file's mode (root only for /etc).
bool writeFile(const QString &path, const QString &text, QString *error);
/// /etc/cron.d's files cron reads (no dots, no backups).
QStringList cronDFiles();

} // namespace CronFiles
