#pragma once

#include "core/CronTable.h"
#include "core/Timers.h"

#include <QDateTime>
#include <QList>
#include <QString>

//
// Every scheduled thing on the machine as one kind of row, like Windows'
// Task Scheduler library: systemd timers (the system's and the user's),
// crontab entries (the user's, root's, /etc/crontab, /etc/cron.d, other
// users' as root), the scripts run-parts runs from /etc/cron.{hourly,...},
// and anacron's jobs. Each says what can be done with it here.
//
struct Task
{
    enum class Kind { Timer, CronEntry, PeriodicScript, AnacronJob };

    Kind kind = Kind::CronEntry;
    QString library;          // the tree node it is listed under
    QString id;               // unique in a listing
    QString name, description;
    bool enabled = true;
    bool running = false;
    QString schedule;         // the cron expression, OnCalendar, or "daily"
    QString trigger;          // in words
    QDateTime next, last;
    QString lastResult;
    QString command;
    QString runAs;
    QString source;           // file, or "crontab of philipp"

    bool canRun = false, canToggle = false, canEdit = false, canDelete = false;

    // Where it lives, to change it.
    Timers::Scope timerScope = Timers::Scope::System;
    Timers::Timer timer;
    QString cronUser;         // user crontab: whose ("" = the caller's own)
    QString cronFile;         // system cron file
    bool cronSystemFormat = false;
    int cronLine = -1;
    QString scriptPath;       // periodic script
};

namespace Tasks {

// Library node ids.
inline const char *kTimersSystem = "timers-system";
inline const char *kTimersUser = "timers-user";
inline const char *kCronMine = "cron-mine";
inline const char *kCronSystem = "cron-system";
inline const char *kCronUsers = "cron-users/";    // + user name
inline const char *kPeriodic = "periodic/";       // + hourly, daily, weekly, monthly
inline const char *kAnacron = "anacron";

struct Listing
{
    QList<Task> tasks;
    QStringList otherCronUsers; // root: users with a crontab
    QStringList errors;
};

bool isRoot();
/// Everything, for a worker thread.
Listing load();

/// What a new or edited task is.
struct Spec
{
    enum class Type { Cron, Timer };
    Type type = Type::Cron;
    bool system = false;      // root: the system's (/etc/cron.d file or /etc/systemd/system)
    QString name, description, command;
    QString cronExpression;   // Cron
    QString onCalendar;       // Timer; empty with atBoot
    bool atBoot = false;
    bool persistent = true;
    QString runAs;            // system tasks
};

/// Creates (\a existing null) or replaces a task. Empty on success, else why.
QString save(const Spec &spec, const Task *existing);
QString setEnabled(const Task &t, bool enabled);
QString remove(const Task &t);
/// Starts it now. A timer starts its service (the result shows in the list);
/// a command runs here, and \a output gets what it printed.
QString runNow(const Task &t, QString *output);
/// What happened when it ran: the journal where there is one.
QString history(const Task &t);

/// The file this program keeps the system crontab entries it creates in.
QString ownCronDFile();

} // namespace Tasks
