#include "lcp/Elevation.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

#include <pwd.h>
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
