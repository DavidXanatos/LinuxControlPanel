#pragma once

#include "core/DeviceInfo.h"

#include <QString>
#include <QStringList>
#include <QVector>

// Facts about the machine as a whole, used for the "Computer" root node and the
// summary that heads an exported report. Everything here comes from files that
// are readable without privileges; DMI fields that require root simply come back
// empty and are reported as restricted.
struct SystemProfile {
    QString hostname;
    QString prettyName;      // best single-line machine description

    // DMI / SMBIOS
    QString systemVendor;
    QString productName;
    QString productVersion;
    QString productSerial;   // usually root-only
    QString productUuid;     // usually root-only
    QString boardVendor;
    QString boardName;
    QString boardVersion;
    QString biosVendor;
    QString biosVersion;
    QString biosDate;
    QString chassisType;
    bool dmiRestricted = false;

    // Kernel
    QString kernelName;
    QString kernelRelease;
    QString kernelVersion;
    QString architecture;
    QString distribution;
    QString uptime;

    // CPU
    QString cpuModel;
    QString cpuVendor;
    int cpuLogicalCount = 0;
    int cpuPhysicalCount = 0;
    int cpuCoresPerSocket = 0;
    int cpuThreadsPerCore = 0;
    QString cpuMaxMHz;
    QString cpuFlagsSummary;
    QStringList cpuCaches;

    // Memory
    qulonglong memTotalBytes = 0;
    qulonglong memAvailableBytes = 0;
    int memoryBlockCount = 0;

    // Virtualisation
    QString virtualization;  // "none", "kvm", "vmware", ...

    // Counts filled in by the UI once the scan is done.
    int deviceCount = 0;
    int problemCount = 0;

    static SystemProfile gather();

    // Ready-made property groups for the Computer node's property pages.
    QVector<PropertyGroup> propertyGroups() const;
};
