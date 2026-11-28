#include "core/Journal.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#include <grp.h>
#include <unistd.h>

#include <algorithm>
#include <vector>

namespace {

QString journalctl()
{
    static const QString path = QStandardPaths::findExecutable(
        QStringLiteral("journalctl"), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
    return path;
}

struct Run
{
    QByteArray out;
    QString error;
};

// journalctl, to the end; a minute is far more than a page of 1000 takes.
Run run(const QStringList &args, int timeoutMs = 60000)
{
    Run r;
    const QString exe = journalctl();
    if (exe.isEmpty()) {
        r.error = QStringLiteral("journalctl was not found. Is this a systemd system?");
        return r;
    }
    QProcess p;
    p.start(exe, args);
    if (!p.waitForStarted(5000)) {
        r.error = QStringLiteral("journalctl could not be started: %1").arg(p.errorString());
        return r;
    }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
        r.error = QStringLiteral("journalctl did not answer in time.");
        return r;
    }
    r.out = p.readAllStandardOutput();
    // Exit 1 with no output is "no entries" for some filters; anything on
    // stderr then is the reason.
    if (p.exitStatus() != QProcess::NormalExit || (p.exitCode() != 0 && r.out.isEmpty())) {
        const QString why = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (!why.isEmpty() && !why.startsWith(QLatin1String("-- No entries")))
            r.error = why;
    }
    return r;
}

JournalEntries parseLines(const QByteArray &out)
{
    JournalEntries entries;
    for (const QByteArray &line : out.split('\n')) {
        if (line.trimmed().isEmpty())
            continue;
        JournalEntry e = JournalEntry::fromJson(line);
        if (!e.cursor.isEmpty())
            entries.append(std::move(e));
    }
    return entries;
}

} // namespace

bool Journal::available()
{
    return !journalctl().isEmpty();
}

bool Journal::seesEverything()
{
    if (::geteuid() == 0)
        return true;
    const int n = ::getgroups(0, nullptr);
    if (n <= 0)
        return false;
    std::vector<gid_t> groups(static_cast<size_t>(n));
    if (::getgroups(n, groups.data()) < 0)
        return false;
    for (const char *name : {"systemd-journal", "adm", "wheel"}) {
        if (const struct group *g = ::getgrnam(name)) {
            if (std::find(groups.cbegin(), groups.cend(), g->gr_gid) != groups.cend())
                return true;
        }
    }
    return false;
}

Journal::Page Journal::readPage(const JournalQuery &query, int count, const QString &afterCursor)
{
    Page page;
    const Run r = run(query.pageArgs(count, afterCursor));
    page.error = r.error;
    page.entries = parseLines(r.out);
    page.more = page.entries.size() >= count;
    return page;
}

QList<Journal::Boot> Journal::boots()
{
    QList<Boot> out;
    const Run r = run({QStringLiteral("--no-pager"), QStringLiteral("--list-boots"),
                       QStringLiteral("--output=json"), QStringLiteral("--quiet")});
    const QJsonDocument doc = QJsonDocument::fromJson(r.out);
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        Boot b;
        b.index = o.value(QStringLiteral("index")).toInt();
        b.id = o.value(QStringLiteral("boot_id")).toString();
        b.first = QDateTime::fromMSecsSinceEpoch(qint64(o.value(QStringLiteral("first_entry")).toDouble() / 1000));
        b.last = QDateTime::fromMSecsSinceEpoch(qint64(o.value(QStringLiteral("last_entry")).toDouble() / 1000));
        if (!b.id.isEmpty())
            out << b;
    }
    std::sort(out.begin(), out.end(), [](const Boot &a, const Boot &b) { return a.index > b.index; });
    return out;
}

QStringList Journal::fieldValues(const QString &field)
{
    const Run r = run({QStringLiteral("--no-pager"), QStringLiteral("--quiet"), QStringLiteral("--field=") + field});
    QStringList values;
    for (const QByteArray &line : r.out.split('\n')) {
        const QString v = QString::fromUtf8(line).trimmed();
        if (!v.isEmpty())
            values << v;
    }
    values.removeDuplicates();
    values.sort(Qt::CaseInsensitive);
    return values;
}

// ---------------------------------------------------------------- follower

JournalFollower::JournalFollower(QObject *parent)
    : QObject(parent)
{
}

JournalFollower::~JournalFollower()
{
    stop();
}

void JournalFollower::start(const JournalQuery &query)
{
    stop();
    const QString exe = journalctl();
    if (exe.isEmpty()) {
        emit failed(QStringLiteral("journalctl was not found."));
        return;
    }
    m_pending.clear();
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &JournalFollower::readOutput);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_process)
            return;
        const QString why = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        if (status != QProcess::NormalExit || code != 0)
            emit failed(why.isEmpty() ? QStringLiteral("journalctl --follow stopped") : why);
    });
    m_process->start(exe, query.followArgs());
}

void JournalFollower::stop()
{
    if (!m_process)
        return;
    QProcess *p = m_process;
    m_process = nullptr; // the finished handler ignores a stop we asked for
    p->disconnect(this);
    p->kill();
    p->waitForFinished(2000);
    p->deleteLater();
}

bool JournalFollower::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

void JournalFollower::readOutput()
{
    if (!m_process)
        return;
    m_pending += m_process->readAllStandardOutput();
    const qsizetype lastNl = m_pending.lastIndexOf('\n');
    if (lastNl < 0)
        return;
    const QByteArray complete = m_pending.left(lastNl + 1);
    m_pending.remove(0, lastNl + 1);
    const JournalEntries entries = parseLines(complete);
    if (!entries.isEmpty())
        emit entriesArrived(entries);
}
