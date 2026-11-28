#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

//
// Running the system's tools (nft, ip, nmcli, systemctl, sysctl, dnsmasq),
// with a log of every change made, as WinBox keeps one.
//
// Test mode (LCP_ROUTER_ROOT=<folder>): the files the tool writes go below
// that folder, and nothing outside the network namespace is touched --
// systemctl and nmcli changes are logged, not run. nft, ip and sysctl act on
// the namespace the tool runs in (unshare -n), so a test changes nothing on
// the machine.
//
namespace Cmd {

struct Result
{
    QByteArray out;
    QString err;
    int code = -1;
    bool ok() const { return code == 0; }
    /// What went wrong, in the tool's words.
    QString message() const;
};

QString tool(const char *name);
bool has(const char *name);

/// Runs a tool to read something (not logged).
Result read(const char *name, const QStringList &args, const QByteArray &input = {}, int timeoutMs = 30000);
/// Runs a tool that changes something: logged; in test mode, systemctl and
/// nmcli are only logged.
Result change(const char *name, const QStringList &args, const QByteArray &input = {}, int timeoutMs = 90000);

bool testMode();
/// /etc/linuxcp/router -- LinuxCP's own files for the router.
QString configDir();
/// /etc/systemd/system, /etc/sysctl.d, /var/lib/linuxcp, /run/linuxcp.
QString unitDir();
QString sysctlDir();
QString stateDir();
QString runDir();
/// A path of the real system, moved below the test folder in test mode.
QString systemPath(const QString &path);

/// Writes \a data atomically (mode 0644 unless given), making the folder.
bool writeFile(const QString &path, const QByteArray &data, QString *error, int mode = 0644);
QByteArray readFile(const QString &path);

/// "nft add rule inet linuxcp input ..." as one would type it.
QString commandLine(const QString &program, const QStringList &args);

struct LogEntry
{
    QDateTime when;
    QString command;
    bool ok = false;
    QString output;
};

class Log : public QObject
{
    Q_OBJECT
public:
    static Log *instance();
    const QList<LogEntry> &entries() const { return m_entries; }
    void add(const LogEntry &e);
    void clear();

signals:
    void added(const Cmd::LogEntry &entry);

private:
    QList<LogEntry> m_entries;
};

} // namespace Cmd
