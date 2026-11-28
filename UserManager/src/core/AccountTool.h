#pragma once

#include "core/Accounts.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

//
// Changes to the accounts, as the shadow tools make them: useradd, usermod,
// userdel, groupadd, groupmod, groupdel, gpasswd, chpasswd, chage. Each change
// is a list of commands, built here and run in order by CommandRunner; they
// need root (the tools refuse otherwise). A password is handed to chpasswd on
// its standard input, never on a command line other processes could read.
//
struct Command
{
    QString program;      // "usermod"
    QStringList args;
    QByteArray input;     // standard input (chpasswd's "name:password")
    QString description;  // for messages: "Changing the account of anna"
};
using Commands = QList<Command>;

namespace AccountTool {

/// A new user, as the New User dialog fills it in.
struct NewUser
{
    QString name;
    QString fullName, room, workPhone, homePhone, other;
    QString password;        // empty: none set (the account stays locked)
    bool mustChangePassword = false;
    bool createHome = true;
    QString home;            // empty: the default (/home/<name>)
    QString shell;
    uint uid = 0;            // 0: the next free one
    QString primaryGroup;    // empty: a new group named like the user
    QStringList groups;      // supplementary
    QDate expires;           // invalid: never
};

/// The edited state of an existing user; compared with \a before.
struct UserEdit
{
    QString name;
    QString fullName, room, workPhone, homePhone, other;
    QString home;
    bool moveHome = false;
    QString shell;
    uint uid = 0;
    QString primaryGroup;
    QStringList groups;
    bool locked = false;
    QDate expires;
    int minDays = -1, maxDays = -1, warnDays = -1, inactiveDays = -1;
    bool mustChangePassword = false;
};

/// Debian's NAME_REGEX: lower case, digits, '-', '_', a trailing '$' for
/// machine accounts; at most 32 characters. Empty when valid, else why not.
QString checkName(const QString &name);

Commands createUser(const NewUser &u);
Commands editUser(const Accounts::User &before, const UserEdit &after);
Commands setPassword(const QString &user, const QString &password, bool mustChange);
Commands setLocked(const QString &user, bool locked);
Commands deleteUser(const QString &user, bool removeHome);

Commands createGroup(const QString &name, uint gid, const QStringList &members);
Commands editGroup(const Accounts::Group &before, const QString &name, uint gid, const QStringList &members);
Commands deleteGroup(const QString &name);

} // namespace AccountTool

/// Runs commands one after another; the first failure stops the rest.
class CommandRunner : public QObject
{
    Q_OBJECT

public:
    explicit CommandRunner(QObject *parent = nullptr);
    void run(const Commands &commands);
    bool isBusy() const { return m_busy; }

signals:
    void progress(const QString &description);
    /// \a ok false: \a message is the failing tool's reason.
    void finished(bool ok, const QString &message);

private:
    void runNext();

    Commands m_queue;
    bool m_busy = false;
    QProcess *m_process = nullptr;
};
