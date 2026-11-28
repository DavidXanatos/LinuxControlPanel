#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

//
// systemd timers, through systemctl and systemd-analyze. A timer created by
// this program is marked (an X-LinuxCP-Task= key, which systemd ignores), and
// only those are edited or deleted here; a package's timer is enabled or
// disabled, never rewritten.
//
namespace Timers {

enum class Scope { System, User };

struct Timer
{
    QString unit;            // "apt-daily.timer"
    QString service;         // "apt-daily.service"
    QString description;
    QStringList onCalendar;  // OnCalendar= expressions
    QStringList monotonic;   // "OnBootSec=15min", "OnUnitActiveSec=1d", ...
    bool persistent = false;
    QString unitFileState;   // enabled, disabled, static, ...
    QString activeState;     // active, inactive
    QDateTime next, last;
    QString serviceResult;   // success, exit-code, ...
    int exitStatus = 0;
    bool serviceRunning = false;
    QString command;         // the service's ExecStart, as a command line
    QString runAs;           // User= of the service
    QString timerFile, serviceFile;
    bool ours = false;       // created by this program
    QString taskName;        // X-LinuxCP-Task=
};

struct Listing
{
    QList<Timer> timers;
    QString error;
};

Listing list(Scope scope);

/// What a timer's schedule means, in words.
QString describe(const Timer &t);
/// "Every day at 03:15" for the forms this program writes, else the expression.
QString describeCalendar(const QString &onCalendar);

/// systemd-analyze calendar: the next \a count elapses, or \a error.
QList<QDateTime> nextElapses(const QString &onCalendar, int count, QString *error);

/// A timer to write: OnCalendar, or at boot (OnBootSec).
struct Spec
{
    QString name, description, command;
    QString onCalendar;      // empty with atBoot
    bool atBoot = false;
    bool persistent = true;  // a run missed while off happens at the next start
    QString runAs;           // system timers: User= (empty: root)
};

/// "lcp-backup-photos": the unit name for a task name.
QString unitBaseName(const QString &taskName);
/// The directory a scope's own timers go in.
QString unitDirectory(Scope scope);

/// Writes NAME.service and NAME.timer, reloads, enables and starts the timer.
/// With \a replacing, the old ones (another name) are removed first.
bool create(Scope scope, const Spec &spec, const Timer *replacing, QString *error);
bool remove(Scope scope, const Timer &t, QString *error);
bool setEnabled(Scope scope, const QString &timerUnit, bool enabled, QString *error);
bool startService(Scope scope, const QString &serviceUnit, QString *error);
/// The service's latest journal lines.
QString history(Scope scope, const QString &serviceUnit, int lines);

/// Escapes a shell command for ExecStart="/bin/sh -c ...": \, ", %, $.
QString execStartFor(const QString &command);

} // namespace Timers
