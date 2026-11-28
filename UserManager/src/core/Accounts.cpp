#include "core/Accounts.h"
#include "lcp/Elevation.h"

#include <QFile>
#include <QHash>
#include <QSet>
#include <QProcess>
#include <QStandardPaths>

#include <pwd.h>
#include <unistd.h>

#include <algorithm>

namespace {

QString findTool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name),
                                          {QStringLiteral("/usr/bin"), QStringLiteral("/bin"),
                                           QStringLiteral("/usr/sbin"), QStringLiteral("/sbin")});
}

QByteArray runRead(const QString &exe, const QStringList &args, int timeoutMs = 15000)
{
    if (exe.isEmpty())
        return {};
    QProcess p;
    p.start(exe, args);
    if (!p.waitForStarted(5000))
        return {};
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    return p.readAllStandardOutput();
}

QDate fromEpochDays(const QString &field)
{
    bool ok = false;
    const qint64 days = field.toLongLong(&ok);
    if (!ok || field.isEmpty())
        return {};
    return QDate(1970, 1, 1).addDays(days);
}

int intOr(const QString &field, int fallback)
{
    bool ok = false;
    const int v = field.toInt(&ok);
    return ok ? v : fallback;
}

} // namespace

bool Accounts::User::canLogin() const
{
    if (shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("/false")))
        return false;
    return !(shadowKnown && (password == Password::Locked || isExpired()));
}

bool Accounts::User::passwordExpired() const
{
    if (!shadowKnown)
        return false;
    if (mustChange)
        return true;
    return maxDays >= 0 && maxDays < 99999 && lastChange.isValid()
        && lastChange.addDays(maxDays) < QDate::currentDate();
}

QString Accounts::User::gecos() const
{
    QStringList parts{fullName, room, workPhone, homePhone, other};
    while (!parts.isEmpty() && parts.last().isEmpty())
        parts.removeLast();
    return parts.join(u',');
}

QString Accounts::User::statusText() const
{
    if (!shadowKnown)
        return shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("/false"))
            ? QStringLiteral("No login shell")
            : QString();
    if (isExpired())
        return QStringLiteral("Account expired");
    if (password == Password::Locked)
        return QStringLiteral("Locked");
    if (password == Password::None)
        return QStringLiteral("No password");
    if (passwordExpired())
        return QStringLiteral("Password expired");
    if (shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("/false")))
        return QStringLiteral("No login shell");
    return QStringLiteral("Active");
}

Accounts::Limits Accounts::limits()
{
    Limits l;
    QFile f(QStringLiteral("/etc/login.defs"));
    if (!f.open(QIODevice::ReadOnly))
        return l;
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QList<QByteArray> parts = raw.simplified().split(' ');
        if (parts.size() < 2 || raw.trimmed().startsWith('#'))
            continue;
        bool ok = false;
        const int v = parts.at(1).toInt(&ok);
        if (!ok)
            continue;
        if (parts.at(0) == "UID_MIN") l.uidMin = v;
        else if (parts.at(0) == "UID_MAX") l.uidMax = v;
        else if (parts.at(0) == "GID_MIN") l.gidMin = v;
        else if (parts.at(0) == "GID_MAX") l.gidMax = v;
    }
    return l;
}

QStringList Accounts::shells()
{
    QStringList out;
    QFile f(QStringLiteral("/etc/shells"));
    if (f.open(QIODevice::ReadOnly)) {
        for (const QByteArray &raw : f.readAll().split('\n')) {
            const QString s = QString::fromUtf8(raw).trimmed();
            if (!s.isEmpty() && !s.startsWith(u'#'))
                out << s;
        }
    }
    for (const char *nl : {"/usr/sbin/nologin", "/bin/false"}) {
        if (!out.contains(QLatin1String(nl)))
            out << QLatin1String(nl);
    }
    return out;
}

bool Accounts::isRoot()
{
    return Lcp::isRoot();
}

QString Accounts::desktopUser()
{
    return Lcp::desktopUserName();
}

Accounts::Snapshot Accounts::read()
{
    Snapshot snap;
    snap.limits = limits();
    const QString getent = findTool("getent");
    if (getent.isEmpty()) {
        snap.error = QStringLiteral("getent was not found");
        return snap;
    }

    // Groups first: names for the users' gids, and the member lists.
    QHash<uint, QString> groupNames;
    QHash<QString, int> groupIndex;
    for (const QByteArray &raw : runRead(getent, {QStringLiteral("group")}).split('\n')) {
        const QList<QByteArray> f = raw.split(':');
        if (f.size() < 4 || f.at(0).isEmpty())
            continue;
        Group g;
        g.name = QString::fromUtf8(f.at(0));
        g.gid = f.at(2).toUInt();
        for (const QByteArray &m : f.at(3).split(',')) {
            if (!m.trimmed().isEmpty())
                g.members << QString::fromUtf8(m.trimmed());
        }
        g.members.sort();
        g.system = int(g.gid) < snap.limits.gidMin || int(g.gid) > snap.limits.gidMax;
        if (groupIndex.contains(g.name))
            continue; // NSS may repeat an entry; the first wins, as for the system
        groupNames.insert(g.gid, g.name);
        groupIndex.insert(g.name, int(snap.groups.size()));
        snap.groups << g;
    }

    // The shadow file, if this process may read it.
    struct Shadow
    {
        QString pwd, lastchg, min, max, warn, inactive, expire;
    };
    QHash<QString, Shadow> shadow;
    QFile sf(QStringLiteral("/etc/shadow"));
    if (sf.open(QIODevice::ReadOnly)) {
        snap.shadowReadable = true;
        for (const QByteArray &raw : sf.readAll().split('\n')) {
            const QList<QByteArray> f = raw.split(':');
            if (f.size() < 8)
                continue;
            shadow.insert(QString::fromUtf8(f.at(0)),
                          Shadow{QString::fromUtf8(f.at(1)), QString::fromUtf8(f.at(2)), QString::fromUtf8(f.at(3)),
                                 QString::fromUtf8(f.at(4)), QString::fromUtf8(f.at(5)), QString::fromUtf8(f.at(6)),
                                 QString::fromUtf8(f.at(7))});
        }
    }

    QSet<QString> seen;
    for (const QByteArray &raw : runRead(getent, {QStringLiteral("passwd")}).split('\n')) {
        const QList<QByteArray> f = raw.split(':');
        if (f.size() < 7 || f.at(0).isEmpty())
            continue;
        User u;
        u.name = QString::fromUtf8(f.at(0));
        if (seen.contains(u.name))
            continue;
        seen.insert(u.name);
        u.uid = f.at(2).toUInt();
        u.gid = f.at(3).toUInt();
        const QStringList gecos = QString::fromUtf8(f.at(4)).split(u',');
        u.fullName = gecos.value(0);
        u.room = gecos.value(1);
        u.workPhone = gecos.value(2);
        u.homePhone = gecos.value(3);
        u.other = gecos.mid(4).join(u',');
        u.home = QString::fromUtf8(f.at(5));
        u.shell = QString::fromUtf8(f.at(6));
        u.primaryGroup = groupNames.value(u.gid, QString::number(u.gid));
        u.system = int(u.uid) < snap.limits.uidMin || int(u.uid) > snap.limits.uidMax;

        if (shadow.contains(u.name)) {
            const Shadow &s = shadow.value(u.name);
            u.shadowKnown = true;
            if (s.pwd.isEmpty())
                u.password = User::Password::None;
            else if (s.pwd.startsWith(u'!') || s.pwd.startsWith(u'*'))
                u.password = User::Password::Locked;
            else
                u.password = User::Password::Set;
            u.mustChange = s.lastchg == QLatin1String("0");
            u.lastChange = u.mustChange ? QDate() : fromEpochDays(s.lastchg);
            u.minDays = intOr(s.min, -1);
            u.maxDays = intOr(s.max, -1);
            u.warnDays = intOr(s.warn, -1);
            u.inactiveDays = intOr(s.inactive, -1);
            u.expires = fromEpochDays(s.expire);
        }
        snap.users << u;
    }

    // Supplementary memberships, and who has each group as primary.
    for (Group &g : snap.groups) {
        for (const QString &m : std::as_const(g.members)) {
            for (User &u : snap.users) {
                if (u.name == m)
                    u.groups << g.name;
            }
        }
    }
    for (User &u : snap.users) {
        u.groups.removeDuplicates();
        u.groups.sort();
        if (groupIndex.contains(u.primaryGroup))
            snap.groups[groupIndex.value(u.primaryGroup)].primaryOf << u.name;
    }

    // Last logins, for the people (not daemons): one `last` call each.
    const QString last = findTool("last");
    for (User &u : snap.users) {
        if (u.system || last.isEmpty())
            continue;
        const QByteArray out = runRead(last, {QStringLiteral("-n"), QStringLiteral("1"),
                                              QStringLiteral("--time-format"), QStringLiteral("iso"), u.name}, 5000);
        const QList<QByteArray> line = out.split('\n').value(0).simplified().split(' ');
        // "philipp tty2 :0 2026-11-27T19:48:50+0100 - still logged in"
        for (const QByteArray &field : line) {
            if (field.size() >= 19 && field.at(4) == '-' && field.contains('T')) {
                u.lastLogin = QDateTime::fromString(QString::fromLatin1(field), Qt::ISODate);
                break;
            }
        }
        u.loggedIn = out.split('\n').value(0).contains("still logged in");
    }

    std::sort(snap.users.begin(), snap.users.end(),
              [](const User &a, const User &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    std::sort(snap.groups.begin(), snap.groups.end(),
              [](const Group &a, const Group &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return snap;
}
