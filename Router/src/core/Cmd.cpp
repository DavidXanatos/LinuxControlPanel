#include "core/Cmd.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

Cmd::Result exec(const QString &exe, const QStringList &args, const QByteArray &input, int timeoutMs)
{
    Cmd::Result r;
    if (exe.isEmpty()) {
        r.err = QStringLiteral("not installed");
        return r;
    }
    QProcess p;
    // The tools' own English words are parsed ("connected", "Error:").
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p.setProcessEnvironment(env);
    p.start(exe, args);
    if (!p.waitForStarted(5000)) {
        r.err = p.errorString();
        return r;
    }
    if (!input.isEmpty())
        p.write(input);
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

QString root()
{
    static const QString r = qEnvironmentVariable("LCP_ROUTER_ROOT");
    return r;
}

} // namespace

QString Cmd::Result::message() const
{
    QString m = err.isEmpty() ? QString::fromUtf8(out).trimmed() : err;
    m.remove(QRegularExpression(QStringLiteral("^Error: ")));
    if (m.isEmpty())
        m = code < 0 ? QStringLiteral("could not be run") : QStringLiteral("failed (exit code %1)").arg(code);
    return m;
}

QString Cmd::tool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name), {QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin"),
                                                                QStringLiteral("/sbin"), QStringLiteral("/bin")});
}

bool Cmd::has(const char *name)
{
    return !tool(name).isEmpty();
}

Cmd::Result Cmd::read(const char *name, const QStringList &args, const QByteArray &input, int timeoutMs)
{
    return exec(tool(name), args, input, timeoutMs);
}

Cmd::Result Cmd::change(const char *name, const QStringList &args, const QByteArray &input, int timeoutMs)
{
    const QString exe = tool(name);
    LogEntry e;
    e.when = QDateTime::currentDateTime();
    e.command = commandLine(QLatin1String(name), args);
    if (!input.isEmpty())
        e.command += QStringLiteral(" <<EOF\n%1EOF").arg(QString::fromUtf8(input.endsWith('\n') ? input : input + '\n'));
    Result r;
    const QByteArray n(name);
    if (testMode() && (n == "systemctl" || n == "nmcli")) {
        r.code = 0;
        e.ok = true;
        e.output = QStringLiteral("(test mode: not run)");
    } else {
        r = exec(exe, args, input, timeoutMs);
        e.ok = r.ok();
        e.output = r.ok() ? QString::fromUtf8(r.out).trimmed() : r.message();
    }
    Log::instance()->add(e);
    return r;
}

bool Cmd::testMode()
{
    return !root().isEmpty();
}

QString Cmd::systemPath(const QString &path)
{
    return testMode() ? root() + path : path;
}

QString Cmd::configDir()
{
    return systemPath(QStringLiteral("/etc/linuxcp/router"));
}

QString Cmd::unitDir()
{
    return systemPath(QStringLiteral("/etc/systemd/system"));
}

QString Cmd::sysctlDir()
{
    return systemPath(QStringLiteral("/etc/sysctl.d"));
}

QString Cmd::stateDir()
{
    return systemPath(QStringLiteral("/var/lib/linuxcp"));
}

QString Cmd::runDir()
{
    return systemPath(QStringLiteral("/run/linuxcp"));
}

bool Cmd::writeFile(const QString &path, const QByteArray &data, QString *error, int mode)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error)
            *error = QStringLiteral("%1 could not be created").arg(QFileInfo(path).absolutePath());
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    f.write(data);
    if (!f.commit()) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    QFile::Permissions p;
    if (mode & 0400) p |= QFile::ReadOwner;
    if (mode & 0200) p |= QFile::WriteOwner;
    if (mode & 0100) p |= QFile::ExeOwner;
    if (mode & 0040) p |= QFile::ReadGroup;
    if (mode & 0020) p |= QFile::WriteGroup;
    if (mode & 0010) p |= QFile::ExeGroup;
    if (mode & 0004) p |= QFile::ReadOther;
    if (mode & 0002) p |= QFile::WriteOther;
    if (mode & 0001) p |= QFile::ExeOther;
    QFile::setPermissions(path, p);
    LogEntry e;
    e.when = QDateTime::currentDateTime();
    e.command = QStringLiteral("write %1").arg(path);
    e.ok = true;
    Log::instance()->add(e);
    return true;
}

QByteArray Cmd::readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString Cmd::commandLine(const QString &program, const QStringList &args)
{
    QStringList parts{program};
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_@%+=:,./-]+$"));
    for (const QString &a : args) {
        if (plain.match(a).hasMatch())
            parts << a;
        else
            parts << u'\'' + QString(a).replace(u'\'', QStringLiteral("'\\''")) + u'\'';
    }
    return parts.join(u' ');
}

Cmd::Log *Cmd::Log::instance()
{
    static Log log;
    return &log;
}

void Cmd::Log::add(const LogEntry &e)
{
    m_entries << e;
    if (m_entries.size() > 2000)
        m_entries.removeFirst();
    emit added(e);
}

void Cmd::Log::clear()
{
    m_entries.clear();
}
