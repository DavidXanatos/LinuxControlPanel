#include "lcp/Elevation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

bool Lcp::isRoot()
{
    return ::geteuid() == 0;
}

uid_t Lcp::desktopUid()
{
    const uid_t uid = ::getuid();
    if (uid != 0)
        return uid;
    for (const char *var : {"PKEXEC_UID", "SUDO_UID"}) {
        bool ok = false;
        const uint who = qEnvironmentVariable(var).toUInt(&ok);
        if (ok)
            return uid_t(who);
    }
    return uid;
}

QString Lcp::desktopUserName()
{
    if (const passwd *pw = ::getpwuid(desktopUid()))
        return QFile::decodeName(pw->pw_name);
    return QString();
}

QString Lcp::desktopHome()
{
    if (const passwd *pw = ::getpwuid(desktopUid()))
        return QFile::decodeName(pw->pw_dir);
    return QDir::homePath();
}

bool Lcp::canElevate()
{
    return !isRoot()
           && !QStandardPaths::findExecutable(QStringLiteral("pkexec"), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")}).isEmpty();
}

void Lcp::giveToDesktopUser(const QString &path)
{
    if (!isRoot())
        return;
    struct stat home;
    if (::stat(QFile::encodeName(desktopHome()).constData(), &home) == 0 && home.st_uid != 0)
        if (::chown(QFile::encodeName(path).constData(), home.st_uid, home.st_gid) != 0)
            return; // stays root's: readable by them, only not theirs to change
}

bool Lcp::makePathForDesktopUser(const QString &dir)
{
    QStringList made;
    const QString home = desktopHome() + u'/';
    for (QString d = dir; !QFileInfo::exists(d) && d.startsWith(home); d = QFileInfo(d).absolutePath())
        made.prepend(d);
    if (!QDir().mkpath(dir))
        return false;
    for (const QString &d : made)
        giveToDesktopUser(d);
    return true;
}
