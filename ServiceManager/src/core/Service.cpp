#include "core/Service.h"

Service::Status Service::status() const
{
    if (active == QLatin1String("active"))
        return sub == QLatin1String("exited") ? Status::Exited : Status::Running;
    if (active == QLatin1String("failed"))
        return Status::Failed;
    if (active == QLatin1String("activating"))
        return Status::Starting;
    if (active == QLatin1String("deactivating"))
        return Status::Stopping;
    if (active == QLatin1String("reloading"))
        return Status::Reloading;
    if (active == QLatin1String("inactive") || active.isEmpty())
        return Status::Stopped;
    return Status::Unknown;
}

Service::StartupType Service::startupType() const
{
    // enabled: started at boot (pulled in by a target) -- Windows' Automatic.
    // disabled: there, but only started by hand or by a dependency -- Manual.
    // masked: cannot be started at all -- Disabled.
    // static / indirect / generated / transient: no install section of their
    // own; they run when something else needs them.
    const QString s = fileState;
    if (s.startsWith(QLatin1String("masked")) || load == QLatin1String("masked"))
        return StartupType::Disabled;
    if (s.startsWith(QLatin1String("enabled")) || s == QLatin1String("linked") || s == QLatin1String("linked-runtime")
        || s == QLatin1String("alias"))
        return StartupType::Automatic;
    if (s == QLatin1String("disabled"))
        return StartupType::Manual;
    if (s == QLatin1String("static") || s == QLatin1String("indirect") || s == QLatin1String("generated")
        || s == QLatin1String("transient"))
        return StartupType::Static;
    return StartupType::Unknown;
}

QString Service::shortName() const
{
    return name.endsWith(QLatin1String(".service")) ? name.chopped(8) : name;
}

QString Service::statusName(Status s)
{
    switch (s) {
    case Status::Running:   return QStringLiteral("Running");
    case Status::Exited:    return QStringLiteral("Active (exited)");
    case Status::Stopped:   return QStringLiteral("Stopped");
    case Status::Failed:    return QStringLiteral("Failed");
    case Status::Starting:  return QStringLiteral("Starting…");
    case Status::Stopping:  return QStringLiteral("Stopping…");
    case Status::Reloading: return QStringLiteral("Reloading…");
    case Status::Unknown:   break;
    }
    return QStringLiteral("Unknown");
}

QString Service::startupTypeName(StartupType t)
{
    switch (t) {
    case StartupType::Automatic: return QStringLiteral("Automatic");
    case StartupType::Manual:    return QStringLiteral("Manual");
    case StartupType::Disabled:  return QStringLiteral("Disabled");
    case StartupType::Static:    return QStringLiteral("Static");
    case StartupType::Unknown:   break;
    }
    return QString();
}

QString Service::startupTypeExplanation(StartupType t)
{
    switch (t) {
    case StartupType::Automatic:
        return QStringLiteral("Automatic: enabled, started at boot (systemctl enable)");
    case StartupType::Manual:
        return QStringLiteral("Manual: disabled, started only by hand or when another unit needs it");
    case StartupType::Disabled:
        return QStringLiteral("Disabled: masked, cannot be started at all (systemctl mask)");
    case StartupType::Static:
        return QStringLiteral("Static: no startup setting of its own; runs when another unit, socket or timer needs it");
    case StartupType::Unknown:
        break;
    }
    return QString();
}
