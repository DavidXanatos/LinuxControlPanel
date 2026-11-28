#pragma once

#include "core/Service.h"

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

//
// The service manager behind the list: systemctl, the tool every systemd
// distribution ships -- no libsystemd or D-Bus code of our own. The reading
// calls are synchronous, meant for a worker thread; changing a service runs
// asynchronously, because systemctl asks polkit, which may show the desktop's
// password dialog and wait for the user.
//
namespace Systemctl {

enum class Scope { System, User };

bool available();

struct Listing
{
    Services services; // sorted by name
    QString error;
};

/// Every service of \a scope: the loaded ones with their state, and the
/// installed unit files that are not loaded. Templates ("x@.service") are left
/// out -- patterns; their instances are listed -- and so are aliases (a second
/// name of a service listed under its own).
Listing list(Scope scope);

/// systemctl show for one unit: the named properties, or every one when
/// \a properties is empty.
QMap<QString, QString> show(Scope scope, const QString &unit, const QStringList &properties = {});
/// systemctl cat: the unit file and its drop-ins, as systemd reads them.
QString cat(Scope scope, const QString &unit, QString *error);
/// The unit's latest journal lines (journalctl -u), oldest first.
QString journal(Scope scope, const QString &unit, int lines, QString *error);

} // namespace Systemctl

/// Runs one systemctl verb on one unit and reports how it went.
class SystemctlJob : public QObject
{
    Q_OBJECT

public:
    /// \a verb: start, stop, restart, reload, enable, disable, mask, unmask.
    SystemctlJob(Systemctl::Scope scope, const QString &verb, const QString &unit, QObject *parent = nullptr);
    ~SystemctlJob() override;

    void start();
    QString verb() const { return m_verb; }
    QString unit() const { return m_unit; }

    /// The arguments systemctl is run with (for tests and the log).
    static QStringList arguments(Systemctl::Scope scope, const QString &verb, const QString &unit);
    /// The verbs that change whether a service starts at boot.
    static bool changesStartup(const QString &verb);

signals:
    /// \a ok false: \a message is systemctl's reason ("Access denied", ...).
    void finished(bool ok, const QString &message);

private:
    Systemctl::Scope m_scope;
    QString m_verb, m_unit;
    QProcess *m_process = nullptr;
};
