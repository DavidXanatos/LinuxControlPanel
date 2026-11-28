#include "core/Systemctl.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>

namespace {

QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
}

QString systemctl()
{
    static const QString path = tool("systemctl");
    return path;
}

QStringList scopeArgs(Systemctl::Scope scope)
{
    return scope == Systemctl::Scope::User ? QStringList{QStringLiteral("--user")} : QStringList();
}

struct Run
{
    QByteArray out;
    QString error;
    int exitCode = -1;
};

Run run(const QString &exe, const QStringList &args, int timeoutMs = 30000)
{
    Run r;
    if (exe.isEmpty()) {
        r.error = QStringLiteral("systemctl was not found. Is this a systemd system?");
        return r;
    }
    QProcess p;
    p.start(exe, args);
    if (!p.waitForStarted(5000)) {
        r.error = p.errorString();
        return r;
    }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
        r.error = QStringLiteral("no answer in time");
        return r;
    }
    r.out = p.readAllStandardOutput();
    r.exitCode = p.exitCode();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        r.error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
    return r;
}

QJsonArray jsonArray(const QByteArray &out)
{
    return QJsonDocument::fromJson(out).array();
}

} // namespace

bool Systemctl::available()
{
    return !systemctl().isEmpty();
}

Systemctl::Listing Systemctl::list(Scope scope)
{
    Listing listing;
    QHash<QString, Service> byName;

    // The loaded units, every state (--all), with what they are doing.
    const Run units = run(systemctl(), scopeArgs(scope) + QStringList{
        QStringLiteral("list-units"), QStringLiteral("--type=service"), QStringLiteral("--all"),
        QStringLiteral("--output=json"), QStringLiteral("--no-pager")});
    if (!units.error.isEmpty() && units.out.isEmpty()) {
        listing.error = units.error;
        return listing;
    }
    for (const QJsonValue &v : jsonArray(units.out)) {
        const QJsonObject o = v.toObject();
        Service s;
        s.name = o.value(QStringLiteral("unit")).toString();
        s.load = o.value(QStringLiteral("load")).toString();
        s.active = o.value(QStringLiteral("active")).toString();
        s.sub = o.value(QStringLiteral("sub")).toString();
        s.description = o.value(QStringLiteral("description")).toString();
        if (!s.name.isEmpty())
            byName.insert(s.name, s);
    }

    // The installed unit files: whether each starts at boot, and the ones
    // not loaded at all (disabled, never needed) -- otherwise missing.
    const Run files = run(systemctl(), scopeArgs(scope) + QStringList{
        QStringLiteral("list-unit-files"), QStringLiteral("--type=service"),
        QStringLiteral("--output=json"), QStringLiteral("--no-pager")});
    for (const QJsonValue &v : jsonArray(files.out)) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QStringLiteral("unit_file")).toString();
        if (name.isEmpty())
            continue;
        Service &s = byName[name];
        if (s.name.isEmpty()) {
            s.name = name;
            s.active = QStringLiteral("inactive");
            s.sub = QStringLiteral("dead");
            s.load = QStringLiteral("not loaded");
        }
        s.fileState = o.value(QStringLiteral("state")).toString();
        s.preset = o.value(QStringLiteral("preset")).toString();
    }

    // Templates are patterns, their instances are listed. Aliases
    // ("sshd.service" for ssh.service, "display-manager.service" for the
    // display manager) are second names of a service that is listed under its
    // own: one service, one row, as Windows has it.
    // Nor units that do not exist: "not-found" with no unit file is a name
    // another unit mentions (After=auditd.service) for software not installed.
    for (const Service &s : std::as_const(byName)) {
        if (s.isTemplate() || s.fileState == QLatin1String("alias"))
            continue;
        if (s.load == QLatin1String("not-found") && s.fileState.isEmpty() && !s.isRunning()
            && s.active != QLatin1String("failed"))
            continue;
        listing.services << s;
    }
    std::sort(listing.services.begin(), listing.services.end(), [](const Service &a, const Service &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    // Units not loaded have no description in either list; one show call for
    // all of them fills it in (it reads the unit files, nothing is started).
    QStringList missing;
    for (const Service &s : std::as_const(listing.services)) {
        if (s.description.isEmpty())
            missing << s.name;
    }
    if (!missing.isEmpty()) {
        const Run shown = run(systemctl(), scopeArgs(scope) + QStringList{QStringLiteral("show"),
                                                                         QStringLiteral("--property=Id,Description"),
                                                                         QStringLiteral("--no-pager")} + missing);
        QHash<QString, QString> descriptions;
        QString id;
        for (const QByteArray &raw : shown.out.split('\n')) {
            const QString line = QString::fromUtf8(raw);
            if (line.startsWith(QLatin1String("Id=")))
                id = line.mid(3);
            else if (line.startsWith(QLatin1String("Description=")) && !id.isEmpty())
                descriptions.insert(id, line.mid(12));
        }
        for (Service &s : listing.services) {
            if (s.description.isEmpty())
                s.description = descriptions.value(s.name);
        }
    }
    return listing;
}

QMap<QString, QString> Systemctl::show(Scope scope, const QString &unit, const QStringList &properties)
{
    QStringList args = scopeArgs(scope) + QStringList{QStringLiteral("show"), QStringLiteral("--no-pager")};
    if (!properties.isEmpty())
        args << QStringLiteral("--property=") + properties.join(u',');
    args << unit;
    const Run r = run(systemctl(), args);
    QMap<QString, QString> out;
    for (const QByteArray &raw : r.out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        const qsizetype eq = line.indexOf(u'=');
        if (eq > 0)
            out.insert(line.left(eq), line.mid(eq + 1));
    }
    return out;
}

QString Systemctl::cat(Scope scope, const QString &unit, QString *error)
{
    const Run r = run(systemctl(), scopeArgs(scope) + QStringList{QStringLiteral("cat"), QStringLiteral("--no-pager"), unit});
    *error = r.error;
    return QString::fromUtf8(r.out);
}

QString Systemctl::journal(Scope scope, const QString &unit, int lines, QString *error)
{
    const QString jc = tool("journalctl");
    QStringList args{QStringLiteral("--no-pager"), QStringLiteral("--quiet"), QStringLiteral("--output=short-iso"),
                     QStringLiteral("--lines=") + QString::number(lines)};
    args << (scope == Systemctl::Scope::User ? QStringLiteral("--user-unit=") : QStringLiteral("--unit=")) + unit;
    const Run r = run(jc.isEmpty() ? QString() : jc, args);
    *error = r.out.isEmpty() ? r.error : QString();
    return QString::fromUtf8(r.out);
}

// ----------------------------------------------------------------- job

SystemctlJob::SystemctlJob(Systemctl::Scope scope, const QString &verb, const QString &unit, QObject *parent)
    : QObject(parent),
      m_scope(scope),
      m_verb(verb),
      m_unit(unit)
{
}

SystemctlJob::~SystemctlJob() = default;

QStringList SystemctlJob::arguments(Systemctl::Scope scope, const QString &verb, const QString &unit)
{
    // systemctl asks polkit itself (with interactive authorization), so the
    // desktop's agent shows its password dialog when a user changes a system
    // service: no need to run the whole program as root.
    //
    // Starting at boot and starting now are two things: "enable" without
    // --now does not start the service, as Windows' "Automatic" does not
    // either -- Start does that. "--" keeps a unit name from being read as an
    // option.
    QStringList args = scopeArgs(scope);
    args << verb << QStringLiteral("--no-pager") << QStringLiteral("--") << unit;
    return args;
}

bool SystemctlJob::changesStartup(const QString &verb)
{
    return verb == QLatin1String("enable") || verb == QLatin1String("disable") || verb == QLatin1String("mask")
        || verb == QLatin1String("unmask");
}

void SystemctlJob::start()
{
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        const QString out = QString::fromLocal8Bit(m_process->readAllStandardOutput()).trimmed();
        const bool ok = status == QProcess::NormalExit && code == 0;
        emit finished(ok, ok ? out : (err.isEmpty() ? QStringLiteral("systemctl exited with %1").arg(code) : err));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit finished(false, QStringLiteral("systemctl could not be started"));
    });
    m_process->start(systemctl(), arguments(m_scope, m_verb, m_unit));
}
