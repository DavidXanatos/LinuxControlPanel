#include "core/Timers.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace {

const QString kMarker = QStringLiteral("X-LinuxCP-Task");

QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
}

QStringList scopeArgs(Timers::Scope s)
{
    return s == Timers::Scope::User ? QStringList{QStringLiteral("--user")} : QStringList();
}

struct Run
{
    QByteArray out;
    QString err;
    int code = -1;
};

// Long timeout: a system change asks polkit, and the user may take a while.
Run run(const QString &exe, const QStringList &args, int timeoutMs = 180000)
{
    Run r;
    if (exe.isEmpty()) {
        r.err = QStringLiteral("not installed");
        return r;
    }
    QProcess p;
    p.start(exe, args);
    if (!p.waitForStarted(5000)) {
        r.err = p.errorString();
        return r;
    }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        r.err = QStringLiteral("no answer in time");
        return r;
    }
    r.out = p.readAllStandardOutput();
    r.err = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
    r.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    return r;
}

QDateTime fromUsec(const QJsonValue &v)
{
    const double us = v.toDouble();
    return us > 0 ? QDateTime::fromMSecsSinceEpoch(qint64(us / 1000)) : QDateTime();
}

// "{ OnCalendar=*-*-* 06:00:00 ; next_elapse=... }  { OnCalendar=... }"
QStringList calendarValues(const QString &prop, const QString &key)
{
    QStringList out;
    const QRegularExpression re(QRegularExpression::escape(key) + QStringLiteral("=([^;}]+)"));
    auto it = re.globalMatch(prop);
    while (it.hasNext())
        out << it.next().captured(1).trimmed();
    return out;
}

QStringList monotonicValues(const QString &prop)
{
    QStringList out;
    const QRegularExpression re(QStringLiteral("\\{ (On[A-Za-z]+Sec)=([^;]+);"));
    auto it = re.globalMatch(prop);
    while (it.hasNext()) {
        const auto m = it.next();
        out << m.captured(1) + u'=' + m.captured(2).trimmed();
    }
    return out;
}

// One `systemctl show` for many units: blocks separated by blank lines.
QList<QHash<QString, QString>> showMany(Timers::Scope scope, const QStringList &units, const QStringList &props)
{
    QList<QHash<QString, QString>> out;
    if (units.isEmpty())
        return out;
    const Run r = run(tool("systemctl"), scopeArgs(scope) + QStringList{QStringLiteral("show"), QStringLiteral("--no-pager"),
                                                                       QStringLiteral("--property=") + props.join(u',')}
                                               + units,
                      30000);
    QHash<QString, QString> cur;
    for (const QByteArray &raw : r.out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.isEmpty()) {
            if (!cur.isEmpty())
                out << cur;
            cur.clear();
            continue;
        }
        const qsizetype eq = line.indexOf(u'=');
        if (eq > 0)
            cur.insert(line.left(eq), line.mid(eq + 1));
    }
    if (!cur.isEmpty())
        out << cur;
    return out;
}

// "{ path=/bin/sh ; argv[]=/bin/sh -c echo hi ; ignore_errors=no ; ... }" -> the command.
QString commandOf(const QString &execStart)
{
    const qsizetype a = execStart.indexOf(QLatin1String("argv[]="));
    if (a < 0)
        return QString();
    const qsizetype end = execStart.indexOf(QLatin1String(" ; ignore_errors"), a);
    QString argv = execStart.mid(a + 7, end < 0 ? -1 : end - a - 7).trimmed();
    // systemctl show gives the arguments as unit-file text: "$$" is still
    // the escaped "$" (expanded only at exec; "%%" it has undone already).
    // Pairs, so a "$$" the user typed ("$$$$" in the file) comes back as "$$".
    argv.replace(QLatin1String("$$"), QLatin1String("$"));
    for (const char *sh : {"/bin/sh -c ", "/usr/bin/sh -c ", "/bin/bash -c ", "/usr/bin/bash -c "}) {
        if (argv.startsWith(QLatin1String(sh)))
            return argv.mid(int(qstrlen(sh)));
    }
    return argv;
}

QString markerValue(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(kMarker + u'='))
            return line.mid(kMarker.size() + 1);
    }
    return QString();
}

QString humanSpan(const QString &span)
{
    // systemd spans: "15min", "1d", "1h 30min", "5s"
    QString s = span;
    s.replace(QRegularExpression(QStringLiteral("\\b(\\d+)min\\b")), QStringLiteral("\\1 min"));
    s.replace(QRegularExpression(QStringLiteral("\\b(\\d+)h\\b")), QStringLiteral("\\1 h"));
    s.replace(QRegularExpression(QStringLiteral("\\b(\\d+)d\\b")), QStringLiteral("\\1 days"));
    s.replace(QRegularExpression(QStringLiteral("\\b(\\d+)w\\b")), QStringLiteral("\\1 weeks"));
    s.replace(QRegularExpression(QStringLiteral("\\b(\\d+)s\\b")), QStringLiteral("\\1 s"));
    s.replace(QStringLiteral("1 days"), QStringLiteral("1 day")).replace(QStringLiteral("1 weeks"), QStringLiteral("1 week"));
    return s;
}

} // namespace

Timers::Listing Timers::list(Scope scope)
{
    Listing listing;
    const QString systemctl = tool("systemctl");
    QHash<QString, Timer> byUnit;

    const Run timers = run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("list-timers"), QStringLiteral("--all"),
                                                                    QStringLiteral("--output=json"), QStringLiteral("--no-pager")},
                           30000);
    if (timers.code != 0 && timers.out.isEmpty()) {
        listing.error = timers.err;
        return listing;
    }
    for (const QJsonValue &v : QJsonDocument::fromJson(timers.out).array()) {
        const QJsonObject o = v.toObject();
        Timer t;
        t.unit = o.value(QStringLiteral("unit")).toString();
        t.service = o.value(QStringLiteral("activates")).toString();
        t.next = fromUsec(o.value(QStringLiteral("next")));
        t.last = fromUsec(o.value(QStringLiteral("last")));
        if (!t.unit.isEmpty())
            byUnit.insert(t.unit, t);
    }
    // Timers that are not loaded (disabled, never started) are only unit files.
    const Run files = run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("list-unit-files"), QStringLiteral("--type=timer"),
                                                                   QStringLiteral("--output=json"), QStringLiteral("--no-pager")},
                          30000);
    for (const QJsonValue &v : QJsonDocument::fromJson(files.out).array()) {
        const QJsonObject o = v.toObject();
        const QString unit = o.value(QStringLiteral("unit_file")).toString();
        if (unit.isEmpty() || unit.contains(QLatin1String("@.")))
            continue;
        Timer &t = byUnit[unit];
        t.unit = unit;
        t.unitFileState = o.value(QStringLiteral("state")).toString();
    }
    if (byUnit.isEmpty())
        return listing;

    const QList<QHash<QString, QString>> shownTimers = showMany(scope, byUnit.keys(), {
        QStringLiteral("Id"), QStringLiteral("Description"), QStringLiteral("TimersCalendar"), QStringLiteral("TimersMonotonic"),
        QStringLiteral("Unit"), QStringLiteral("UnitFileState"), QStringLiteral("ActiveState"), QStringLiteral("FragmentPath"),
        QStringLiteral("Persistent")});
    QStringList services;
    for (const auto &p : shownTimers) {
        if (!byUnit.contains(p.value(QStringLiteral("Id"))))
            continue;
        Timer &t = byUnit[p.value(QStringLiteral("Id"))];
        t.description = p.value(QStringLiteral("Description"));
        t.onCalendar = calendarValues(p.value(QStringLiteral("TimersCalendar")), QStringLiteral("OnCalendar"));
        t.monotonic = monotonicValues(p.value(QStringLiteral("TimersMonotonic")));
        if (t.service.isEmpty())
            t.service = p.value(QStringLiteral("Unit"));
        t.unitFileState = p.value(QStringLiteral("UnitFileState"), t.unitFileState);
        t.activeState = p.value(QStringLiteral("ActiveState"));
        t.timerFile = p.value(QStringLiteral("FragmentPath"));
        t.persistent = p.value(QStringLiteral("Persistent")) == QLatin1String("yes");
        t.taskName = markerValue(t.timerFile);
        t.ours = !t.taskName.isEmpty();
        if (!t.service.isEmpty())
            services << t.service;
    }
    const QList<QHash<QString, QString>> shownServices = showMany(scope, services, {
        QStringLiteral("Id"), QStringLiteral("ExecStart"), QStringLiteral("Result"), QStringLiteral("ExecMainStatus"),
        QStringLiteral("ActiveState"), QStringLiteral("User"), QStringLiteral("FragmentPath"), QStringLiteral("Description")});
    QHash<QString, QHash<QString, QString>> serviceProps;
    for (const auto &p : shownServices)
        serviceProps.insert(p.value(QStringLiteral("Id")), p);
    for (Timer &t : byUnit) {
        const auto p = serviceProps.value(t.service);
        t.command = commandOf(p.value(QStringLiteral("ExecStart")));
        t.serviceResult = p.value(QStringLiteral("Result"));
        t.exitStatus = p.value(QStringLiteral("ExecMainStatus")).toInt();
        t.serviceRunning = p.value(QStringLiteral("ActiveState")) == QLatin1String("activating")
            || p.value(QStringLiteral("ActiveState")) == QLatin1String("active");
        t.runAs = p.value(QStringLiteral("User"));
        t.serviceFile = p.value(QStringLiteral("FragmentPath"));
        if (t.description.isEmpty())
            t.description = p.value(QStringLiteral("Description"));
        listing.timers << t;
    }
    std::sort(listing.timers.begin(), listing.timers.end(),
              [](const Timer &a, const Timer &b) { return a.unit.compare(b.unit, Qt::CaseInsensitive) < 0; });
    return listing;
}

QString Timers::describeCalendar(const QString &c)
{
    const QString s = c.simplified();
    if (s == QLatin1String("daily") || s == QLatin1String("*-*-* 00:00:00"))
        return QStringLiteral("Every day at 00:00");
    if (s == QLatin1String("weekly") || s == QLatin1String("Mon *-*-* 00:00:00"))
        return QStringLiteral("Every Monday at 00:00");
    if (s == QLatin1String("monthly") || s == QLatin1String("*-*-01 00:00:00"))
        return QStringLiteral("On the 1st of every month at 00:00");
    if (s == QLatin1String("hourly") || s == QLatin1String("*-*-* *:00:00"))
        return QStringLiteral("Every hour");
    if (s == QLatin1String("yearly") || s == QLatin1String("annually"))
        return QStringLiteral("Every year on 1 January at 00:00");
    static const QRegularExpression daily(QStringLiteral("^\\*-\\*-\\* (\\d{1,2}):(\\d{2})(:00)?$"));
    if (const auto m = daily.match(s); m.hasMatch())
        return QStringLiteral("Every day at %1:%2").arg(m.captured(1).toInt(), 2, 10, QLatin1Char('0')).arg(m.captured(2));
    static const QRegularExpression days(QStringLiteral("^([A-Za-z,.]+) \\*-\\*-\\* (\\d{1,2}):(\\d{2})(:00)?$"));
    if (const auto m = days.match(s); m.hasMatch())
        return QStringLiteral("At %1:%2 on %3").arg(m.captured(2).toInt(), 2, 10, QLatin1Char('0')).arg(m.captured(3), m.captured(1));
    static const QRegularExpression monthly(QStringLiteral("^\\*-\\*-(\\d{1,2}) (\\d{1,2}):(\\d{2})(:00)?$"));
    if (const auto m = monthly.match(s); m.hasMatch())
        return QStringLiteral("On day %1 of every month at %2:%3").arg(m.captured(1).toInt()).arg(m.captured(2).toInt(), 2, 10, QLatin1Char('0')).arg(m.captured(3));
    static const QRegularExpression minutes(QStringLiteral("^\\*-\\*-\\* \\*:00/(\\d+)(:00)?$|^\\*:0/(\\d+)$"));
    if (const auto m = minutes.match(s); m.hasMatch())
        return QStringLiteral("Every %1 minutes").arg(m.captured(1).isEmpty() ? m.captured(3) : m.captured(1));
    static const QRegularExpression hourly(QStringLiteral("^\\*-\\*-\\* \\*:(\\d{2})(:00)?$"));
    if (const auto m = hourly.match(s); m.hasMatch())
        return QStringLiteral("Every hour at minute %1").arg(m.captured(1).toInt());
    return QStringLiteral("Calendar: %1").arg(s);
}

QString Timers::describe(const Timer &t)
{
    QStringList parts;
    for (const QString &c : t.onCalendar)
        parts << describeCalendar(c);
    for (const QString &m : t.monotonic) {
        const QString key = m.section(u'=', 0, 0), span = humanSpan(m.section(u'=', 1));
        if (key == QLatin1String("OnBootSec"))
            parts << QStringLiteral("%1 after boot").arg(span);
        else if (key == QLatin1String("OnStartupSec"))
            parts << QStringLiteral("%1 after the service manager started").arg(span);
        else if (key == QLatin1String("OnUnitActiveSec"))
            parts << QStringLiteral("every %1 after the last run").arg(span);
        else if (key == QLatin1String("OnUnitInactiveSec"))
            parts << QStringLiteral("%1 after the last run finished").arg(span);
        else if (key == QLatin1String("OnActiveSec"))
            parts << QStringLiteral("%1 after the timer started").arg(span);
        else
            parts << m;
    }
    return parts.join(QStringLiteral("; "));
}

QList<QDateTime> Timers::nextElapses(const QString &onCalendar, int count, QString *error)
{
    QList<QDateTime> out;
    const Run r = run(tool("systemd-analyze"),
                      {QStringLiteral("calendar"), QStringLiteral("--iterations=") + QString::number(count), onCalendar}, 10000);
    if (r.code != 0) {
        *error = r.err.isEmpty() ? QStringLiteral("not a calendar expression") : r.err.section(u'\n', 0, 0);
        return out;
    }
    // "    Next elapse: Sun 2026-11-29 03:15:00 CET" and "Iteration #2: ..."
    static const QRegularExpression re(QStringLiteral("(?:Next elapse|Iteration #\\d+): \\w+ (\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2})"));
    auto it = re.globalMatch(QString::fromUtf8(r.out));
    while (it.hasNext())
        out << QDateTime::fromString(it.next().captured(1), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (out.isEmpty())
        *error = QStringLiteral("it never elapses");
    return out;
}

QString Timers::unitBaseName(const QString &taskName)
{
    QString slug;
    for (QChar c : taskName.toLower()) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            slug += c;
        else if (!slug.endsWith(u'-'))
            slug += u'-';
    }
    while (slug.endsWith(u'-'))
        slug.chop(1);
    while (slug.startsWith(u'-'))
        slug.remove(0, 1);
    return QStringLiteral("lcp-") + (slug.isEmpty() ? QStringLiteral("task") : slug.left(60));
}

QString Timers::unitDirectory(Scope scope)
{
    return scope == Scope::System ? QStringLiteral("/etc/systemd/system")
                                  : QDir::homePath() + QStringLiteral("/.config/systemd/user");
}

QString Timers::execStartFor(const QString &command)
{
    // systemd unquotes ExecStart itself, expands %specifiers and $VARS: so
    // the command becomes one double-quoted argument of sh -c, with
    // backslash, quote, % and $ escaped -- sh sees exactly what was typed.
    QString c = command;
    c.replace(u'\\', QStringLiteral("\\\\"));
    c.replace(u'"', QStringLiteral("\\\""));
    c.replace(u'%', QStringLiteral("%%"));
    c.replace(u'$', QStringLiteral("$$"));
    c.replace(u'\n', u' ');
    return QStringLiteral("/bin/sh -c \"%1\"").arg(c);
}

bool Timers::create(Scope scope, const Spec &spec, const Timer *replacing, QString *error)
{
    const QString base = unitBaseName(spec.name);
    const QString dir = unitDirectory(scope);
    if (!QDir().mkpath(dir)) {
        *error = QStringLiteral("cannot create %1").arg(dir);
        return false;
    }
    if (replacing && replacing->unit != base + QStringLiteral(".timer")) {
        // Renamed: the old pair goes, the new one is written below.
        if (!remove(scope, *replacing, error))
            return false;
    }
    QString name = spec.name;
    name.replace(u'\n', u' ');
    QString desc = spec.description.isEmpty() ? spec.name : spec.description;
    desc.replace(u'\n', u' ');
    desc.replace(u'%', QStringLiteral("%%"));

    QString service = QStringLiteral("# Created by the LinuxCP Task Scheduler.\n[Unit]\nDescription=%1\n%2=%3\n\n"
                                     "[Service]\nType=oneshot\nExecStart=%4\n")
                          .arg(desc, kMarker, name, execStartFor(spec.command));
    if (scope == Scope::System && !spec.runAs.isEmpty() && spec.runAs != QLatin1String("root"))
        service += QStringLiteral("User=%1\n").arg(spec.runAs);
    QString timer = QStringLiteral("# Created by the LinuxCP Task Scheduler.\n[Unit]\nDescription=%1 (schedule)\n%2=%3\n\n[Timer]\n")
                        .arg(desc, kMarker, name);
    if (spec.atBoot)
        timer += QStringLiteral("OnBootSec=1min\n");
    else
        timer += QStringLiteral("OnCalendar=%1\n").arg(spec.onCalendar);
    if (spec.persistent && !spec.atBoot)
        timer += QStringLiteral("Persistent=true\n");
    timer += QStringLiteral("\n[Install]\nWantedBy=timers.target\n");

    for (const auto &[file, text] : {std::pair{dir + u'/' + base + QStringLiteral(".service"), service},
                                     std::pair{dir + u'/' + base + QStringLiteral(".timer"), timer}}) {
        QSaveFile f(file);
        if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
            *error = QStringLiteral("%1: %2").arg(file, f.errorString());
            return false;
        }
    }
    const QString systemctl = tool("systemctl");
    const Run reload = run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("daemon-reload")});
    if (reload.code != 0) {
        *error = reload.err;
        return false;
    }
    // A schedule change on a running timer needs a restart to take effect.
    const Run enable = run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("enable"), QStringLiteral("--now"),
                                                                    base + QStringLiteral(".timer")});
    if (enable.code != 0) {
        *error = enable.err;
        return false;
    }
    run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("restart"), base + QStringLiteral(".timer")});
    return true;
}

bool Timers::remove(Scope scope, const Timer &t, QString *error)
{
    if (!t.ours) {
        *error = QStringLiteral("%1 comes from a package; it can be disabled, not deleted").arg(t.unit);
        return false;
    }
    const QString systemctl = tool("systemctl");
    run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("disable"), QStringLiteral("--now"), t.unit});
    for (const QString &f : {t.timerFile, t.serviceFile}) {
        if (!f.isEmpty() && QFile::exists(f) && !QFile::remove(f)) {
            *error = QStringLiteral("cannot remove %1").arg(f);
            return false;
        }
    }
    run(systemctl, scopeArgs(scope) + QStringList{QStringLiteral("daemon-reload")});
    return true;
}

bool Timers::setEnabled(Scope scope, const QString &timerUnit, bool enabled, QString *error)
{
    const Run r = run(tool("systemctl"), scopeArgs(scope) + QStringList{enabled ? QStringLiteral("enable") : QStringLiteral("disable"),
                                                                       QStringLiteral("--now"), QStringLiteral("--"), timerUnit});
    if (r.code != 0) {
        *error = r.err.isEmpty() ? QStringLiteral("systemctl failed") : r.err;
        return false;
    }
    return true;
}

bool Timers::startService(Scope scope, const QString &serviceUnit, QString *error)
{
    // --no-block: a long job runs on; its result shows in Last Result.
    const Run r = run(tool("systemctl"), scopeArgs(scope) + QStringList{QStringLiteral("start"), QStringLiteral("--no-block"),
                                                                       QStringLiteral("--"), serviceUnit});
    if (r.code != 0) {
        *error = r.err.isEmpty() ? QStringLiteral("systemctl failed") : r.err;
        return false;
    }
    return true;
}

QString Timers::history(Scope scope, const QString &serviceUnit, int lines)
{
    const Run r = run(tool("journalctl"), {QStringLiteral("--no-pager"), QStringLiteral("--quiet"),
                                           QStringLiteral("--output=short-iso"), QStringLiteral("--lines=") + QString::number(lines),
                                           (scope == Scope::User ? QStringLiteral("--user-unit=") : QStringLiteral("--unit=")) + serviceUnit},
                      20000);
    return QString::fromUtf8(r.out);
}
