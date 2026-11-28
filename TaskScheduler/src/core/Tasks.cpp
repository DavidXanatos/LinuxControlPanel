#include "core/Tasks.h"

#include "core/CronSchedule.h"
#include "lcp/Elevation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <functional>

#include <pwd.h>
#include <unistd.h>

namespace {

QString me()
{
    if (const struct passwd *pw = ::getpwuid(::geteuid()))
        return QString::fromLocal8Bit(pw->pw_name);
    return QString();
}

// A name for an entry that has none: the program it runs, past the "cd / &&"
// and "test -x x ||" guards cron lines often start with; "run-parts
// /etc/cron.hourly" says which directory.
QString nameForCommand(const QString &command)
{
    static const QRegularExpression runParts(QStringLiteral("run-parts\\s+(?:--\\S+\\s+)*(\\S+)"));
    if (const auto m = runParts.match(command); m.hasMatch())
        return QStringLiteral("run-parts %1").arg(m.captured(1).remove(u';').remove(u'}'));
    QString rest = command;
    rest.remove(QRegularExpression(QStringLiteral("^\\s*if\\s+")));
    static const QRegularExpression guard(QStringLiteral("^\\s*(?:cd\\s+\\S+|test\\s[^|&;]*|\\[[^\\]]*\\])\\s*(?:&&|\\|\\||;)\\s*"));
    for (int i = 0; i < 4; ++i) {
        const auto m = guard.match(rest);
        if (!m.hasMatch())
            break;
        rest = rest.mid(m.capturedLength());
    }
    rest.remove(QRegularExpression(QStringLiteral("^[{(\\s]+")));
    // Leading assignments ("SERVICE_MODE=1 /usr/sbin/x") and "then".
    rest.remove(QRegularExpression(QStringLiteral("^(?:[A-Za-z_][A-Za-z0-9_]*=\\S*\\s+|then\\s+)+")));
    QString program = rest.section(u' ', 0, 0);
    program.remove(u'"').remove(u'\'');
    program = program.section(u'/', -1);
    return program.isEmpty() ? command.left(40) : program;
}

void fillCronTiming(Task &t)
{
    CronSchedule s;
    if (!s.parse(t.schedule))
        return;
    t.trigger = s.describe();
    if (t.enabled && !s.isReboot())
        t.next = s.next(QDateTime::currentDateTime());
}

QList<Task> cronTasks(const CronTable &table, const QString &library, const QString &source, const QString &cronUser,
                      const QString &cronFile, bool editable)
{
    QList<Task> out;
    for (const CronTable::Entry &e : table.entries()) {
        Task t;
        t.kind = Task::Kind::CronEntry;
        t.library = library;
        t.id = QStringLiteral("cron:%1:%2:%3").arg(cronFile.isEmpty() ? QStringLiteral("~") + cronUser : cronFile).arg(e.line).arg(e.command);
        // A package names its /etc/cron.d file after what it does: that is the
        // better name for its entries than a guess from the command.
        if (!e.name.isEmpty())
            t.name = e.name;
        else if (cronFile.startsWith(QLatin1String("/etc/cron.d/")))
            t.name = QFileInfo(cronFile).fileName();
        else
            t.name = nameForCommand(e.command);
        t.description = e.description;
        t.enabled = e.enabled;
        t.schedule = e.schedule;
        t.command = e.command;
        t.runAs = table.systemFormat() ? e.user : (cronUser.isEmpty() ? me() : cronUser);
        t.source = source;
        t.cronUser = cronUser;
        t.cronFile = cronFile;
        t.cronSystemFormat = table.systemFormat();
        t.cronLine = e.line;
        t.canRun = editable;
        t.canToggle = editable;
        t.canEdit = editable;
        t.canDelete = editable;
        fillCronTiming(t);
        out << t;
    }
    return out;
}

QString runCapture(const QString &program, const QStringList &args, QString *output, int timeoutMs = 600000)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(5000))
        return p.errorString();
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        *output = QString::fromLocal8Bit(p.readAll());
        return QStringLiteral("still running after %1 minutes; stopped").arg(timeoutMs / 60000);
    }
    *output = QString::fromLocal8Bit(p.readAll());
    if (p.exitStatus() != QProcess::NormalExit)
        return QStringLiteral("it crashed");
    if (p.exitCode() != 0)
        return QStringLiteral("it exited with code %1").arg(p.exitCode());
    return QString();
}

} // namespace

bool Tasks::isRoot()
{
    return Lcp::isRoot();
}

QString Tasks::ownCronDFile()
{
    return QStringLiteral("/etc/cron.d/linuxcp-tasks");
}

Tasks::Listing Tasks::load()
{
    Listing l;
    const bool root = isRoot();

    // --- systemd timers
    const auto addTimers = [&](Timers::Scope scope, const char *library) {
        const Timers::Listing timers = Timers::list(scope);
        if (!timers.error.isEmpty())
            l.errors << timers.error;
        for (const Timers::Timer &tm : timers.timers) {
            Task t;
            t.kind = Task::Kind::Timer;
            t.library = QLatin1String(library);
            t.id = QStringLiteral("timer:%1:%2").arg(QLatin1String(library), tm.unit);
            t.name = tm.ours ? tm.taskName : tm.unit.chopped(6); // without ".timer"
            t.description = tm.description;
            t.enabled = tm.unitFileState.startsWith(QLatin1String("enabled")) || tm.activeState == QLatin1String("active");
            t.running = tm.serviceRunning;
            t.schedule = (tm.onCalendar + tm.monotonic).join(QStringLiteral("; "));
            t.trigger = Timers::describe(tm);
            t.next = tm.next;
            t.last = tm.last;
            if (tm.last.isValid())
                t.lastResult = tm.serviceResult == QLatin1String("success")
                    ? QStringLiteral("Success")
                    : QStringLiteral("Failed (%1, exit %2)").arg(tm.serviceResult).arg(tm.exitStatus);
            t.command = tm.command;
            t.runAs = scope == Timers::Scope::User ? me() : (tm.runAs.isEmpty() ? QStringLiteral("root") : tm.runAs);
            t.source = tm.timerFile;
            t.timerScope = scope;
            t.timer = tm;
            // enable/disable/start go through systemctl, which asks polkit for
            // system units; writing unit files needs root (system) or nothing.
            const bool writable = scope == Timers::Scope::User || root;
            t.canRun = !tm.service.isEmpty();
            t.canToggle = tm.unitFileState != QLatin1String("static") && !tm.unitFileState.startsWith(QLatin1String("masked"));
            t.canEdit = tm.ours && writable;
            t.canDelete = tm.ours && writable;
            l.tasks << t;
        }
    };
    addTimers(Timers::Scope::System, kTimersSystem);
    if (!root)
        addTimers(Timers::Scope::User, kTimersUser);

    // --- the caller's own crontab (root's, as root)
    QString err;
    const QString mine = CronFiles::readUserCrontab(QString(), &err);
    if (!err.isEmpty())
        l.errors << err;
    l.tasks << cronTasks(CronTable(mine, false), QLatin1String(kCronMine),
                         QStringLiteral("crontab of %1").arg(me()), QString(), QString(), true);

    // --- the system's: /etc/crontab and /etc/cron.d (readable by all, root writes)
    QStringList systemFiles{QStringLiteral("/etc/crontab")};
    systemFiles << CronFiles::cronDFiles();
    for (const QString &file : systemFiles) {
        QString ferr;
        const QString text = CronFiles::readFile(file, &ferr);
        if (!ferr.isEmpty())
            continue;
        l.tasks << cronTasks(CronTable(text, true), QLatin1String(kCronSystem), file, QString(), file, root);
    }

    // --- other users' crontabs (root only can read them)
    if (root) {
        for (const QString &user : CronFiles::usersWithCrontabs()) {
            if (user == me())
                continue;
            QString uerr;
            const QString text = CronFiles::readUserCrontab(user, &uerr);
            l.otherCronUsers << user;
            l.tasks << cronTasks(CronTable(text, false), QLatin1String(kCronUsers) + user,
                                 QStringLiteral("crontab of %1").arg(user), user, QString(), true);
        }
    }

    // --- run-parts directories
    struct Period
    {
        const char *name, *trigger;
    };
    for (const Period &p : {Period{"hourly", "Every hour (run-parts, /etc/crontab)"},
                            Period{"daily", "Every day (anacron, or /etc/crontab at 06:25)"},
                            Period{"weekly", "Every week (anacron, or /etc/crontab on Sundays at 06:47)"},
                            Period{"monthly", "Every month (anacron, or /etc/crontab on the 1st at 06:52)"}}) {
        const QDir dir(QStringLiteral("/etc/cron.") + QLatin1String(p.name));
        for (const QFileInfo &fi : dir.entryInfoList(QDir::Files, QDir::Name)) {
            // run-parts skips names with dots and files that are not executable.
            if (fi.fileName().contains(u'.') || fi.fileName() == QLatin1String("0anacron"))
                continue;
            Task t;
            t.kind = Task::Kind::PeriodicScript;
            t.library = QLatin1String(kPeriodic) + QLatin1String(p.name);
            t.id = QStringLiteral("periodic:") + fi.filePath();
            t.name = fi.fileName();
            t.enabled = fi.isExecutable();
            t.schedule = QLatin1String(p.name);
            t.trigger = QLatin1String(p.trigger);
            t.command = fi.filePath();
            t.runAs = QStringLiteral("root");
            t.source = fi.filePath();
            t.scriptPath = fi.filePath();
            t.canRun = root;
            t.canToggle = root; // run-parts runs only executable files
            l.tasks << t;
        }
    }

    // --- anacron
    QString aerr;
    const QString anacrontab = CronFiles::readFile(QStringLiteral("/etc/anacrontab"), &aerr);
    for (const QString &raw : anacrontab.split(u'\n')) {
        const QString line = raw.trimmed();
        // Comments, and variable lines (SHELL=, START_HOURS_RANGE=, ...).
        static const QRegularExpression assignment(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*\\s*="));
        if (line.isEmpty() || line.startsWith(u'#') || assignment.match(line).hasMatch())
            continue;
        const QStringList f = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (f.size() < 4)
            continue;
        Task t;
        t.kind = Task::Kind::AnacronJob;
        t.library = QLatin1String(kAnacron);
        t.id = QStringLiteral("anacron:") + f.at(2);
        t.name = f.at(2);
        // The period: days, or @daily / @weekly / @monthly / @yearly.
        const QString period = f.at(0);
        QString every;
        if (period == QLatin1String("1") || period == QLatin1String("@daily"))
            every = QStringLiteral("day");
        else if (period == QLatin1String("7") || period == QLatin1String("@weekly"))
            every = QStringLiteral("week");
        else if (period == QLatin1String("@monthly"))
            every = QStringLiteral("month");
        else if (period == QLatin1String("@yearly") || period == QLatin1String("@annually"))
            every = QStringLiteral("year");
        else
            every = QStringLiteral("%1 days").arg(period);
        t.schedule = period;
        t.trigger = QStringLiteral("Every %1, %2 min after anacron starts (catches up runs missed while off)").arg(every, f.at(1));
        t.command = f.mid(3).join(u' ');
        t.runAs = QStringLiteral("root");
        t.source = QStringLiteral("/etc/anacrontab");
        t.canRun = root;
        l.tasks << t;
    }
    return l;
}

// ------------------------------------------------------------- changing

namespace {

QString writeCron(const Task &t, const std::function<bool(CronTable &)> &change)
{
    QString err;
    if (!t.cronFile.isEmpty()) {
        const QString text = CronFiles::readFile(t.cronFile, &err);
        if (!err.isEmpty())
            return err;
        CronTable table(text, t.cronSystemFormat);
        if (!change(table))
            return QStringLiteral("the entry is no longer where it was; refresh and try again");
        return CronFiles::writeFile(t.cronFile, table.text(), &err) ? QString() : err;
    }
    const QString text = CronFiles::readUserCrontab(t.cronUser, &err);
    if (!err.isEmpty())
        return err;
    CronTable table(text, false);
    if (!change(table))
        return QStringLiteral("the entry is no longer where it was; refresh and try again");
    return CronFiles::writeUserCrontab(t.cronUser, table.text(), &err) ? QString() : err;
}

CronTable::Entry entryFor(const Tasks::Spec &s)
{
    CronTable::Entry e;
    e.schedule = s.cronExpression.simplified();
    e.command = s.command.simplified().isEmpty() ? QString() : s.command;
    e.command.replace(u'\n', u' ');
    e.user = s.runAs.isEmpty() ? QStringLiteral("root") : s.runAs;
    e.name = s.name;
    e.description = s.description;
    return e;
}

} // namespace

QString Tasks::save(const Spec &spec, const Task *existing)
{
    if (spec.command.trimmed().isEmpty())
        return QStringLiteral("A command is needed.");
    if (spec.type == Spec::Type::Timer) {
        if (spec.system && !isRoot())
            return QStringLiteral("System timers need root.");
        Timers::Spec ts;
        ts.name = spec.name;
        ts.description = spec.description;
        ts.command = spec.command;
        ts.onCalendar = spec.onCalendar;
        ts.atBoot = spec.atBoot;
        ts.persistent = spec.persistent;
        ts.runAs = spec.runAs;
        QString err;
        const Timers::Scope scope = spec.system ? Timers::Scope::System : Timers::Scope::User;
        const Timers::Timer *replacing = existing && existing->kind == Task::Kind::Timer ? &existing->timer : nullptr;
        return Timers::create(scope, ts, replacing, &err) ? QString() : err;
    }

    QString why;
    CronSchedule check;
    if (!check.parse(spec.cronExpression, &why))
        return QStringLiteral("The schedule is not valid: %1.").arg(why);
    const CronTable::Entry e = entryFor(spec);
    if (existing && existing->kind == Task::Kind::CronEntry) {
        const int line = existing->cronLine;
        CronTable::Entry edited = e;
        edited.enabled = existing->enabled;
        if (!existing->cronSystemFormat)
            edited.user.clear();
        return writeCron(*existing, [line, edited](CronTable &table) { return table.replace(line, edited); });
    }
    if (spec.system) {
        // A system entry this program adds goes in a file of its own, never
        // into /etc/crontab or a package's file in /etc/cron.d.
        if (!isRoot())
            return QStringLiteral("System cron jobs need root.");
        Task target;
        target.cronFile = ownCronDFile();
        target.cronSystemFormat = true;
        if (!QFile::exists(target.cronFile)) {
            QString err;
            if (!CronFiles::writeFile(target.cronFile,
                                      QStringLiteral("# Tasks created by the LinuxCP Task Scheduler.\n"
                                                     "SHELL=/bin/sh\nPATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin\n"),
                                      &err))
                return err;
        }
        return writeCron(target, [e](CronTable &table) {
            table.add(e);
            return true;
        });
    }
    Task target; // the caller's own crontab
    CronTable::Entry mineEntry = e;
    mineEntry.user.clear();
    return writeCron(target, [mineEntry](CronTable &table) {
        table.add(mineEntry);
        return true;
    });
}

QString Tasks::setEnabled(const Task &t, bool enabled)
{
    QString err;
    switch (t.kind) {
    case Task::Kind::Timer:
        return Timers::setEnabled(t.timerScope, t.timer.unit, enabled, &err) ? QString() : err;
    case Task::Kind::CronEntry: {
        const int line = t.cronLine;
        return writeCron(t, [line, enabled](CronTable &table) { return table.setEnabled(line, enabled); });
    }
    case Task::Kind::PeriodicScript: {
        QFile::Permissions p = QFile::permissions(t.scriptPath);
        const QFile::Permissions x = QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther;
        p = enabled ? (p | x) : (p & ~x);
        return QFile::setPermissions(t.scriptPath, p) ? QString() : QStringLiteral("cannot change %1").arg(t.scriptPath);
    }
    case Task::Kind::AnacronJob:
        break;
    }
    return QStringLiteral("This task cannot be switched off here.");
}

QString Tasks::remove(const Task &t)
{
    QString err;
    switch (t.kind) {
    case Task::Kind::Timer:
        return Timers::remove(t.timerScope, t.timer, &err) ? QString() : err;
    case Task::Kind::CronEntry: {
        const int line = t.cronLine;
        const QString why = writeCron(t, [line](CronTable &table) { return table.remove(line); });
        // This program's own /etc/cron.d file goes once its last task has:
        // nothing of it is left behind.
        if (why.isEmpty() && t.cronFile == ownCronDFile()) {
            QString rerr;
            if (CronTable(CronFiles::readFile(t.cronFile, &rerr), true).entries().isEmpty())
                QFile::remove(t.cronFile);
        }
        return why;
    }
    default:
        break;
    }
    return QStringLiteral("This task belongs to a package and cannot be deleted here.");
}

QString Tasks::runNow(const Task &t, QString *output)
{
    QString err;
    switch (t.kind) {
    case Task::Kind::Timer:
        return Timers::startService(t.timerScope, t.timer.service, &err) ? QString() : err;
    case Task::Kind::CronEntry:
    case Task::Kind::AnacronJob:
    case Task::Kind::PeriodicScript: {
        const QString sh = QStringLiteral("/bin/sh");
        // As cron would: through sh, as the entry's user. Root runs another
        // user's entry as that user (runuser), never as root.
        const QString user = t.runAs;
        if (isRoot() && !user.isEmpty() && user != QLatin1String("root") && user != me()) {
            const QString runuser = QStandardPaths::findExecutable(QStringLiteral("runuser"),
                                                                   {QStringLiteral("/usr/sbin"), QStringLiteral("/sbin")});
            return runCapture(runuser, {QStringLiteral("-u"), user, QStringLiteral("--"), sh, QStringLiteral("-c"), t.command}, output);
        }
        if (!isRoot() && !user.isEmpty() && user != me())
            return QStringLiteral("This task runs as %1: Restart as root to run it.").arg(user);
        return runCapture(sh, {QStringLiteral("-c"), t.command}, output);
    }
    }
    return QString();
}

QString Tasks::history(const Task &t)
{
    if (t.kind == Task::Kind::Timer && !t.timer.service.isEmpty()) {
        const QString h = Timers::history(t.timerScope, t.timer.service, 200);
        return h.isEmpty() ? QStringLiteral("(no runs in the journal yet)") : h;
    }
    // cron logs each run as "CRON[pid]: (user) CMD (command)" -- in the
    // system journal, which only root and the systemd-journal group read.
    const QString journalctl = QStandardPaths::findExecutable(QStringLiteral("journalctl"), {QStringLiteral("/usr/bin")});
    QProcess p;
    p.start(journalctl, {QStringLiteral("--no-pager"), QStringLiteral("--quiet"), QStringLiteral("--output=short-iso"),
                         QStringLiteral("-t"), QStringLiteral("CRON"), QStringLiteral("--lines=2000")});
    p.waitForFinished(20000);
    const QString needle = t.kind == Task::Kind::PeriodicScript ? QStringLiteral("run-parts") : t.command.left(60);
    QStringList lines;
    for (const QString &l : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n')) {
        if (!needle.isEmpty() && l.contains(needle))
            lines << l;
    }
    if (lines.isEmpty())
        return isRoot() ? QStringLiteral("(no runs of this entry in cron's log)")
                        : QStringLiteral("(cron logs its runs in the system journal, which only root and the "
                                         "systemd-journal group can read: File → Restart as root)");
    return lines.mid(qMax<qsizetype>(0, lines.size() - 200)).join(u'\n');
}
