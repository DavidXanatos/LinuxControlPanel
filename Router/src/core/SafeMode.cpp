#include "core/SafeMode.h"

#include "core/Cmd.h"
#include "core/Nft.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>

#include <csignal>

namespace {

QString shellQuote(const QString &s)
{
    return u'\'' + QString(s).replace(u'\'', QStringLiteral("'\\''")) + u'\'';
}

} // namespace

SafeMode *SafeMode::instance()
{
    static SafeMode s;
    return &s;
}

SafeMode::SafeMode()
{
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, [this] {
        const int left = secondsLeft();
        emit tick(left);
        if (left <= 0) {
            // The helper runs the undo now; read the state again once it has.
            m_timer->stop();
            QTimer::singleShot(2500, this, [this] {
                Cmd::LogEntry e;
                e.when = QDateTime::currentDateTime();
                e.command = QStringLiteral("Safe Mode: undone after %1 s (sh %2)").arg(m_timeout).arg(scriptPath());
                e.ok = QFileInfo::exists(Cmd::runDir() + QStringLiteral("/safe-mode-undone"));
                e.output = e.ok ? QString() : QStringLiteral("the undo script did not report back");
                Cmd::Log::instance()->add(e);
                m_helper = 0;
                forget();
                emit rolledBack();
                emit stateChanged();
            });
        }
    });
}

QString SafeMode::scriptPath() const
{
    return Cmd::runDir() + QStringLiteral("/safe-mode-undo.sh");
}

int SafeMode::secondsLeft() const
{
    if (!m_helper || !m_deadline.isValid())
        return -1;
    return int(qMax<qint64>(0, QDateTime::currentDateTime().secsTo(m_deadline)));
}

bool SafeMode::start(QString *error)
{
    if (m_active)
        return true;
    if (!QDir().mkpath(Cmd::runDir())) {
        if (error)
            *error = QStringLiteral("%1 could not be created").arg(Cmd::runDir());
        return false;
    }
    m_snapshot = QString::fromUtf8(Nft::dump());
    m_active = true;
    forget();
    emit stateChanged();
    return true;
}

void SafeMode::firewallChange()
{
    if (m_active)
        m_firewallTouched = true;
}

void SafeMode::backupFile(const QString &path)
{
    if (!m_active || m_backedUp.contains(path))
        return;
    m_backedUp.insert(path);
    QString backup;
    if (QFileInfo::exists(path)) {
        backup = Cmd::runDir() + QStringLiteral("/safe-mode-%1.bak").arg(m_files.size());
        QFile::remove(backup);
        QFile::copy(path, backup);
    }
    m_files << qMakePair(path, backup);
}

void SafeMode::addUndo(const QString &program, const QStringList &args)
{
    if (!m_active)
        return;
    QStringList parts{program};
    for (const QString &a : args)
        parts << shellQuote(a);
    QString line = parts.join(u' ');
    // In test mode nothing outside the namespace is touched, not even by the undo.
    if (Cmd::testMode() && (program == QLatin1String("systemctl") || program == QLatin1String("nmcli")))
        line = QStringLiteral("# (test mode) ") + line;
    m_undo.prepend(line);
}

void SafeMode::changed()
{
    if (!m_active)
        return;
    arm();
    emit stateChanged();
}

QString SafeMode::writeScript() const
{
    QStringList s;
    s << QStringLiteral("#!/bin/sh");
    s << QStringLiteral("# LinuxCP Router, Safe Mode: puts back what was changed since %1.")
             .arg(QDateTime::currentDateTime().toString(Qt::ISODate));
    // Commands first (they may write files), then the files, then the firewall.
    s << m_undo;
    for (const auto &[path, backup] : m_files)
        s << (backup.isEmpty() ? QStringLiteral("rm -f %1").arg(shellQuote(path))
                               : QStringLiteral("cp -p %1 %2").arg(shellQuote(backup), shellQuote(path)));
    if (m_firewallTouched) {
        const QString snap = Cmd::runDir() + QStringLiteral("/safe-mode-ruleset.nft");
        QFile f(snap);
        if (f.open(QIODevice::WriteOnly))
            f.write(QStringLiteral("flush ruleset\n%1").arg(m_snapshot).toUtf8());
        s << QStringLiteral("%1 -f %2").arg(Cmd::tool("nft").isEmpty() ? QStringLiteral("nft") : Cmd::tool("nft"), shellQuote(snap));
    }
    s << QStringLiteral("echo done > %1").arg(shellQuote(Cmd::runDir() + QStringLiteral("/safe-mode-undone")));
    QString error;
    Cmd::writeFile(scriptPath(), (s.join(u'\n') + u'\n').toUtf8(), &error, 0700);
    return scriptPath();
}

void SafeMode::arm()
{
    disarm();
    QFile::remove(Cmd::runDir() + QStringLiteral("/safe-mode-undone"));
    const QString script = writeScript();
    qint64 pid = 0;
    // Detached, so it outlives this program.
    if (QProcess::startDetached(QStringLiteral("/bin/sh"),
                                {QStringLiteral("-c"), QStringLiteral("sleep %1 && exec /bin/sh %2").arg(m_timeout).arg(shellQuote(script))},
                                QString(), &pid)) {
        m_helper = pid;
        m_deadline = QDateTime::currentDateTime().addSecs(m_timeout);
        m_timer->start();
        emit tick(m_timeout);
    }
}

void SafeMode::disarm()
{
    if (m_helper > 0)
        ::kill(pid_t(m_helper), SIGTERM);
    m_helper = 0;
    m_deadline = QDateTime();
    m_timer->stop();
}

void SafeMode::forget()
{
    m_undo.clear();
    m_files.clear();
    m_backedUp.clear();
    m_firewallTouched = false;
    if (m_active)
        m_snapshot = QString::fromUtf8(Nft::dump());
}

void SafeMode::keep()
{
    disarm();
    forget();
    emit tick(-1);
    emit stateChanged();
}

bool SafeMode::undoNow(QString *error)
{
    disarm();
    if (!hasChanges())
        return true;
    const QString script = writeScript();
    const Cmd::Result r = Cmd::change("sh", {script});
    forget();
    emit tick(-1);
    emit rolledBack();
    emit stateChanged();
    if (!r.ok() && error)
        *error = r.message();
    return r.ok();
}

void SafeMode::stop()
{
    keep();
    m_active = false;
    emit stateChanged();
}
