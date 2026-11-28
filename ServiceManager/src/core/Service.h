#pragma once

#include <QList>
#include <QString>

//
// One systemd service, as the list shows it: the live state from
// `systemctl list-units` and the enablement from `systemctl list-unit-files`,
// merged by name -- so a service that is not loaded (disabled and never
// started) is listed too, and a running transient one without a unit file.
//
struct Service
{
    // Windows' Service Control Manager words for what systemd calls the states.
    enum class Status { Running, Exited, Stopped, Failed, Starting, Stopping, Reloading, Unknown };
    enum class StartupType { Automatic, Manual, Disabled, Static, Unknown };

    QString name;        // "ssh.service"
    QString description; // "OpenBSD Secure Shell server"
    QString load;        // loaded, not-found, masked, ...
    QString active;      // active, inactive, failed, activating, deactivating, reloading
    QString sub;         // running, exited, dead, failed, ...
    QString fileState;   // enabled, disabled, static, masked, indirect, generated, transient, alias, ...
    QString preset;      // the vendor's default: enabled, disabled, or empty

    Status status() const;
    StartupType startupType() const;
    bool isRunning() const { return active == QLatin1String("active") || active == QLatin1String("reloading"); }
    bool isMasked() const { return fileState.startsWith(QLatin1String("masked")) || load == QLatin1String("masked"); }
    /// A template ("getty@.service") is a pattern for instances, not something to start.
    bool isTemplate() const { return name.contains(QLatin1String("@.")); }
    /// The name without ".service", as the list shows it.
    QString shortName() const;

    static QString statusName(Status s);
    static QString startupTypeName(StartupType t);
    /// What a startup type does in systemd terms, for tooltips.
    static QString startupTypeExplanation(StartupType t);
};

using Services = QList<Service>;
