#include "core/CronTable.h"

#include "core/CronSchedule.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <unistd.h>

namespace {
const QString kDisabled = QStringLiteral("#lcp-disabled# ");
const QString kTask = QStringLiteral("#lcp-task: ");
} // namespace

CronTable::CronTable(const QString &text, bool systemFormat)
    : m_lines(text.split(u'\n')),
      m_system(systemFormat)
{
    // A trailing newline is not a line of its own.
    if (!m_lines.isEmpty() && m_lines.last().isEmpty())
        m_lines.removeLast();
}

int CronTable::scheduleTokens(const QStringList &t)
{
    if (t.isEmpty())
        return 0;
    if (t.first().startsWith(u'@'))
        return 1;
    return t.size() >= 6 ? 5 : 0;
}

bool CronTable::parseEntry(const QString &raw, Entry *e) const
{
    QString line = raw.trimmed();
    e->enabled = true;
    if (line.startsWith(kDisabled.trimmed())) {
        line = line.mid(kDisabled.trimmed().size()).trimmed();
        e->enabled = false;
    } else if (line.isEmpty() || line.startsWith(u'#')) {
        return false;
    }
    // A variable assignment: NAME=value (the name has no spaces).
    static const QRegularExpression assign(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*\\s*="));
    if (assign.match(line).hasMatch())
        return false;
    const QStringList tokens = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const int n = scheduleTokens(tokens);
    if (n == 0)
        return false;
    const int needed = n + (m_system ? 2 : 1);
    if (tokens.size() < needed)
        return false;
    e->schedule = tokens.mid(0, n).join(u' ');
    if (!CronSchedule().parse(e->schedule))
        return false;
    if (m_system)
        e->user = tokens.at(n);
    // The command is the rest of the line verbatim (its spacing matters).
    int pos = 0;
    for (int i = 0; i < n + (m_system ? 1 : 0); ++i) {
        pos = int(line.indexOf(tokens.at(i), pos)) + int(tokens.at(i).size());
    }
    e->command = line.mid(pos).trimmed();
    return true;
}

QList<CronTable::Entry> CronTable::entries() const
{
    QList<Entry> out;
    for (int i = 0; i < m_lines.size(); ++i) {
        Entry e;
        if (!parseEntry(m_lines.at(i), &e))
            continue;
        e.line = i;
        if (i > 0 && m_lines.at(i - 1).startsWith(kTask)) {
            const QString meta = m_lines.at(i - 1).mid(kTask.size());
            const qsizetype bar = meta.indexOf(QLatin1String(" | "));
            e.name = (bar < 0 ? meta : meta.left(bar)).trimmed();
            e.description = bar < 0 ? QString() : meta.mid(bar + 3).trimmed();
            e.nameLine = i - 1;
        }
        out << e;
    }
    return out;
}

QString CronTable::text() const
{
    return m_lines.isEmpty() ? QString() : m_lines.join(u'\n') + u'\n';
}

QString CronTable::lineFor(const Entry &e) const
{
    QString line = e.schedule + u' ';
    if (m_system)
        line += (e.user.isEmpty() ? QStringLiteral("root") : e.user) + u' ';
    line += e.command;
    return e.enabled ? line : kDisabled + line;
}

QString CronTable::nameLineFor(const Entry &e)
{
    if (e.name.isEmpty())
        return QString();
    QString meta = e.name;
    meta.replace(u'\n', u' ').replace(QLatin1String(" | "), QLatin1String(" / "));
    QString desc = e.description;
    desc.replace(u'\n', u' ');
    return kTask + meta + (desc.isEmpty() ? QString() : QStringLiteral(" | ") + desc);
}

void CronTable::add(const Entry &e)
{
    const QString name = nameLineFor(e);
    if (!name.isEmpty())
        m_lines << name;
    m_lines << lineFor(e);
}

bool CronTable::replace(int line, const Entry &e)
{
    if (line < 0 || line >= m_lines.size())
        return false;
    m_lines[line] = lineFor(e);
    const QString name = nameLineFor(e);
    const bool hasNameLine = line > 0 && m_lines.at(line - 1).startsWith(kTask);
    if (hasNameLine && name.isEmpty())
        m_lines.removeAt(line - 1);
    else if (hasNameLine)
        m_lines[line - 1] = name;
    else if (!name.isEmpty())
        m_lines.insert(line, name);
    return true;
}

bool CronTable::remove(int line)
{
    if (line < 0 || line >= m_lines.size())
        return false;
    m_lines.removeAt(line);
    if (line > 0 && m_lines.at(line - 1).startsWith(kTask))
        m_lines.removeAt(line - 1);
    return true;
}

bool CronTable::setEnabled(int line, bool enabled)
{
    if (line < 0 || line >= m_lines.size())
        return false;
    Entry e;
    if (!parseEntry(m_lines.at(line), &e))
        return false;
    e.enabled = enabled;
    m_lines[line] = lineFor(e);
    return true;
}

// ------------------------------------------------------------------ files

namespace {

QString crontabTool()
{
    return QStandardPaths::findExecutable(QStringLiteral("crontab"), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
}

QStringList userArgs(const QString &user)
{
    // -u only when root acts on someone else; a user names nobody.
    return (::geteuid() == 0 && !user.isEmpty()) ? QStringList{QStringLiteral("-u"), user} : QStringList();
}

} // namespace

QString CronFiles::readUserCrontab(const QString &user, QString *error)
{
    const QString exe = crontabTool();
    if (exe.isEmpty()) {
        *error = QStringLiteral("crontab is not installed (apt install cron)");
        return QString();
    }
    QProcess p;
    p.start(exe, userArgs(user) + QStringList{QStringLiteral("-l")});
    p.waitForFinished(10000);
    const QString err = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
    if (p.exitCode() != 0) {
        // "no crontab for x" is not an error: the table is empty.
        if (!err.contains(QLatin1String("no crontab")))
            *error = err;
        return QString();
    }
    return QString::fromUtf8(p.readAllStandardOutput());
}

bool CronFiles::writeUserCrontab(const QString &user, const QString &text, QString *error)
{
    QProcess p;
    // Nothing left: no crontab at all (crontab -r), as before the first task,
    // rather than an empty one.
    if (text.trimmed().isEmpty()) {
        p.start(crontabTool(), userArgs(user) + QStringList{QStringLiteral("-r")});
        p.waitForFinished(10000);
        return true; // "no crontab" to remove is fine too
    }
    p.start(crontabTool(), userArgs(user) + QStringList{QStringLiteral("-")});
    if (!p.waitForStarted(5000)) {
        *error = p.errorString();
        return false;
    }
    p.write(text.toUtf8());
    p.closeWriteChannel();
    p.waitForFinished(10000);
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        *error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (error->isEmpty())
            *error = QStringLiteral("crontab refused the table");
        return false;
    }
    return true;
}

QStringList CronFiles::usersWithCrontabs()
{
    const QDir dir(QStringLiteral("/var/spool/cron/crontabs"));
    return dir.entryList(QDir::Files, QDir::Name);
}

QString CronFiles::readFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}

bool CronFiles::writeFile(const QString &path, const QString &text, QString *error)
{
    const QFile::Permissions perms = QFileInfo::exists(path) ? QFile::permissions(path)
                                                             : (QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup
                                                                | QFile::ReadOther);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        *error = f.errorString();
        return false;
    }
    f.write(text.toUtf8());
    if (!f.commit()) {
        *error = f.errorString();
        return false;
    }
    QFile::setPermissions(path, perms);
    return true;
}

QStringList CronFiles::cronDFiles()
{
    // cron ignores names with dots (dpkg backups, editors' leftovers).
    QStringList out;
    const QDir dir(QStringLiteral("/etc/cron.d"));
    for (const QString &name : dir.entryList(QDir::Files, QDir::Name)) {
        if (!name.contains(u'.') && !name.endsWith(u'~'))
            out << dir.filePath(name);
    }
    return out;
}
