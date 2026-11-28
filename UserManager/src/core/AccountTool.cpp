#include "core/AccountTool.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

QString tool(const QString &name)
{
    return QStandardPaths::findExecutable(name, {QStringLiteral("/usr/sbin"), QStringLiteral("/sbin"),
                                                 QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
}

QString gecosOf(const QString &full, const QString &room, const QString &work, const QString &home,
                const QString &other)
{
    // passwd fields are ':'-separated and GECOS parts ','-separated: neither
    // may appear inside a part.
    QStringList parts;
    for (QString p : {full, room, work, home, other}) {
        p.remove(u':');
        p.replace(u',', u' ');
        p.remove(u'\n');
        parts << p.trimmed();
    }
    while (!parts.isEmpty() && parts.last().isEmpty())
        parts.removeLast();
    return parts.join(u',');
}

QString dateArg(const QDate &d)
{
    // usermod/useradd -e: YYYY-MM-DD, or "" (an empty argument) for never.
    return d.isValid() ? d.toString(Qt::ISODate) : QString();
}

Command cmd(const char *program, const QStringList &args, const QString &description, const QByteArray &input = {})
{
    return Command{QLatin1String(program), args, input, description};
}

} // namespace

QString AccountTool::checkName(const QString &name)
{
    if (name.isEmpty())
        return QStringLiteral("A name is needed.");
    if (name.size() > 32)
        return QStringLiteral("At most 32 characters.");
    static const QRegularExpression re(QStringLiteral("^[a-z_][-a-z0-9_]*\\$?$"));
    if (!re.match(name).hasMatch())
        return QStringLiteral("Lower-case letters, digits, '-' and '_' only, starting with a letter or '_'.");
    return QString();
}

Commands AccountTool::createUser(const NewUser &u)
{
    Commands out;
    QStringList args;
    args << (u.createHome ? QStringLiteral("--create-home") : QStringLiteral("--no-create-home"));
    const QString gecos = gecosOf(u.fullName, u.room, u.workPhone, u.homePhone, u.other);
    if (!gecos.isEmpty())
        args << QStringLiteral("--comment") << gecos;
    if (!u.shell.isEmpty())
        args << QStringLiteral("--shell") << u.shell;
    if (!u.home.isEmpty())
        args << QStringLiteral("--home-dir") << u.home;
    if (u.uid > 0)
        args << QStringLiteral("--uid") << QString::number(u.uid);
    if (u.primaryGroup.isEmpty())
        args << QStringLiteral("--user-group");
    else
        args << QStringLiteral("--no-user-group") << QStringLiteral("--gid") << u.primaryGroup;
    if (!u.groups.isEmpty())
        args << QStringLiteral("--groups") << u.groups.join(u',');
    if (u.expires.isValid())
        args << QStringLiteral("--expiredate") << dateArg(u.expires);
    args << QStringLiteral("--") << u.name;
    out << cmd("useradd", args, QStringLiteral("Creating the user %1").arg(u.name));
    if (!u.password.isEmpty())
        out << setPassword(u.name, u.password, u.mustChangePassword);
    return out;
}

Commands AccountTool::editUser(const Accounts::User &b, const UserEdit &a)
{
    Commands out;
    QStringList args;
    const QString gecosBefore = b.gecos();
    const QString gecosAfter = gecosOf(a.fullName, a.room, a.workPhone, a.homePhone, a.other);
    if (gecosAfter != gecosBefore)
        args << QStringLiteral("--comment") << gecosAfter;
    if (!a.shell.isEmpty() && a.shell != b.shell)
        args << QStringLiteral("--shell") << a.shell;
    if (!a.home.isEmpty() && a.home != b.home) {
        args << QStringLiteral("--home") << a.home;
        if (a.moveHome)
            args << QStringLiteral("--move-home");
    }
    if (a.uid > 0 && a.uid != b.uid)
        args << QStringLiteral("--uid") << QString::number(a.uid);
    if (!a.primaryGroup.isEmpty() && a.primaryGroup != b.primaryGroup)
        args << QStringLiteral("--gid") << a.primaryGroup;
    QStringList groupsBefore = b.groups, groupsAfter = a.groups;
    groupsBefore.sort();
    groupsAfter.sort();
    if (groupsAfter != groupsBefore)
        args << QStringLiteral("--groups") << groupsAfter.join(u','); // the complete list: added and removed
    if (a.expires != b.expires)
        args << QStringLiteral("--expiredate") << dateArg(a.expires);
    const bool wasLocked = b.shadowKnown && b.password == Accounts::User::Password::Locked;
    if (b.shadowKnown && a.locked != wasLocked)
        args << (a.locked ? QStringLiteral("--lock") : QStringLiteral("--unlock"));
    if (a.name != b.name)
        args << QStringLiteral("--login") << a.name;
    if (!args.isEmpty()) {
        args << QStringLiteral("--") << b.name;
        out << cmd("usermod", args, QStringLiteral("Changing the account of %1").arg(b.name));
    }

    // Password aging, under the name the account has now.
    if (b.shadowKnown) {
        QStringList aging;
        const auto put = [&aging](const char *opt, int before, int after) {
            if (after != before)
                aging << QLatin1String(opt) << QString::number(after);
        };
        put("--mindays", b.minDays, a.minDays);
        put("--maxdays", b.maxDays, a.maxDays);
        put("--warndays", b.warnDays, a.warnDays);
        put("--inactive", b.inactiveDays, a.inactiveDays);
        if (a.mustChangePassword && !b.mustChange)
            aging << QStringLiteral("--lastday") << QStringLiteral("0");
        if (!aging.isEmpty()) {
            aging << QStringLiteral("--") << a.name;
            out << cmd("chage", aging, QStringLiteral("Setting the password rules of %1").arg(a.name));
        }
    }
    return out;
}

Commands AccountTool::setPassword(const QString &user, const QString &password, bool mustChange)
{
    Commands out;
    // chpasswd reads "name:password" lines; the password never appears in
    // the process list. A ':' in the password is fine -- only the first one
    // separates -- but a newline would start another line.
    QByteArray line = user.toUtf8() + ':' + password.toUtf8();
    line.replace('\n', "");
    out << cmd("chpasswd", {}, QStringLiteral("Setting the password of %1").arg(user), line + '\n');
    if (mustChange)
        out << cmd("chage", {QStringLiteral("--lastday"), QStringLiteral("0"), QStringLiteral("--"), user},
                   QStringLiteral("Asking %1 to change the password at the next login").arg(user));
    return out;
}

Commands AccountTool::setLocked(const QString &user, bool locked)
{
    return {cmd("usermod", {locked ? QStringLiteral("--lock") : QStringLiteral("--unlock"), QStringLiteral("--"), user},
                (locked ? QStringLiteral("Locking %1") : QStringLiteral("Unlocking %1")).arg(user))};
}

Commands AccountTool::deleteUser(const QString &user, bool removeHome)
{
    QStringList args;
    if (removeHome)
        args << QStringLiteral("--remove");
    args << QStringLiteral("--") << user;
    return {cmd("userdel", args, QStringLiteral("Deleting the user %1").arg(user))};
}

Commands AccountTool::createGroup(const QString &name, uint gid, const QStringList &members)
{
    Commands out;
    QStringList args;
    if (gid > 0)
        args << QStringLiteral("--gid") << QString::number(gid);
    args << QStringLiteral("--") << name;
    out << cmd("groupadd", args, QStringLiteral("Creating the group %1").arg(name));
    if (!members.isEmpty())
        out << cmd("gpasswd", {QStringLiteral("--members"), members.join(u','), name},
                   QStringLiteral("Setting the members of %1").arg(name));
    return out;
}

Commands AccountTool::editGroup(const Accounts::Group &b, const QString &name, uint gid, const QStringList &members)
{
    Commands out;
    QStringList args;
    if (gid > 0 && gid != b.gid)
        args << QStringLiteral("--gid") << QString::number(gid);
    if (name != b.name)
        args << QStringLiteral("--new-name") << name;
    if (!args.isEmpty()) {
        args << QStringLiteral("--") << b.name;
        out << cmd("groupmod", args, QStringLiteral("Changing the group %1").arg(b.name));
    }
    QStringList before = b.members, after = members;
    before.sort();
    after.sort();
    if (after != before)
        // The complete list; an empty one clears the group.
        out << cmd("gpasswd", {QStringLiteral("--members"), after.join(u','), name},
                   QStringLiteral("Setting the members of %1").arg(name));
    return out;
}

Commands AccountTool::deleteGroup(const QString &name)
{
    return {cmd("groupdel", {QStringLiteral("--"), name}, QStringLiteral("Deleting the group %1").arg(name))};
}

// ----------------------------------------------------------------- runner

CommandRunner::CommandRunner(QObject *parent)
    : QObject(parent)
{
}

void CommandRunner::run(const Commands &commands)
{
    if (m_busy || commands.isEmpty()) {
        if (commands.isEmpty())
            emit finished(true, QString());
        return;
    }
    m_queue = commands;
    m_busy = true;
    runNext();
}

void CommandRunner::runNext()
{
    if (m_queue.isEmpty()) {
        m_busy = false;
        emit finished(true, QString());
        return;
    }
    const Command c = m_queue.takeFirst();
    const QString exe = tool(c.program);
    if (exe.isEmpty()) {
        m_queue.clear();
        m_busy = false;
        emit finished(false, QStringLiteral("%1 was not found.").arg(c.program));
        return;
    }
    emit progress(c.description);
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this, c](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (status != QProcess::NormalExit || code != 0) {
            m_queue.clear();
            m_busy = false;
            emit finished(false, QStringLiteral("%1 failed: %2")
                                     .arg(c.description, err.isEmpty() ? QStringLiteral("exit code %1").arg(code) : err));
            return;
        }
        runNext();
    });
    m_process->start(exe, c.args);
    if (!c.input.isEmpty())
        m_process->write(c.input);
    m_process->closeWriteChannel();
}
