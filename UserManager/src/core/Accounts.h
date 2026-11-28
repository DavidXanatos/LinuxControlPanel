#pragma once

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

//
// The local accounts, as getent reports them (so NSS sources are included),
// with /etc/shadow's password state and aging when it is readable -- by root
// only. Nothing here changes anything; see AccountTool for that.
//
namespace Accounts {

struct Limits
{
    int uidMin = 1000, uidMax = 60000, gidMin = 1000, gidMax = 60000; // /etc/login.defs
};

struct User
{
    enum class Password { Set, Locked, None, Unknown };

    QString name;
    uint uid = 0;
    uint gid = 0;
    QString primaryGroup;   // the group gid names
    QStringList groups;     // supplementary groups, sorted
    QString fullName, room, workPhone, homePhone, other; // GECOS, comma-separated in passwd
    QString home, shell;
    bool system = false;    // outside UID_MIN..UID_MAX (root, daemons, nobody)

    // /etc/shadow, root only (shadowKnown false otherwise).
    bool shadowKnown = false;
    Password password = Password::Unknown;
    QDate lastChange;       // invalid: never, or "must change now" (mustChange)
    bool mustChange = false;// lastchg 0: change at next login
    int minDays = -1, maxDays = -1, warnDays = -1, inactiveDays = -1; // -1: not set
    QDate expires;          // account expiry, invalid: never

    QDateTime lastLogin;    // from wtmp (last); invalid: never or unknown
    bool loggedIn = false;

    bool canLogin() const;
    bool isExpired() const { return expires.isValid() && expires <= QDate::currentDate(); }
    bool passwordExpired() const;
    QString gecos() const;  // the passwd field, from the parts
    QString statusText() const;
};

struct Group
{
    QString name;
    uint gid = 0;
    QStringList members;     // supplementary members (group file)
    QStringList primaryOf;   // users whose primary group this is
    bool system = false;
};

struct Snapshot
{
    QList<User> users;   // sorted by name
    QList<Group> groups; // sorted by name
    Limits limits;
    bool shadowReadable = false;
    QString error;
};

/// Reads everything; meant for a worker thread (last logins run `last`).
Snapshot read();
Limits limits();
/// The login shells /etc/shells lists, plus the usual no-login ones.
QStringList shells();
bool isRoot();
/// The person behind this program: for a root instance started from a
/// desktop, the user who elevated (PKEXEC_UID / SUDO_UID).
QString desktopUser();

} // namespace Accounts
