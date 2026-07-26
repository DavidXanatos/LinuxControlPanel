#pragma once

#include "core/DeviceInfo.h"
#include "core/DeviceScanner.h"
#include "core/SystemProfile.h"

#include <QString>
#include <QVector>

// Builds the grouped property lists shown on each property page. Kept out of
// the widgets so the exporter can reuse exactly the same content.
namespace DeviceDetail {

enum class Section {
    Identification, // names, ids, class, location
    BusDetails,     // whatever is specific to PCI/USB/block/net/...
    Driver,         // bound driver and backing kernel module
    Resources,      // IRQ / memory / I/O and IOMMU group
    Power,          // runtime PM and wakeup state
    SysfsAttributes,// every scalar attribute of the device directory
    Uevent,         // the kernel's own uevent key/value pairs
    Topology,       // parent, children, class devices, device nodes
};

QVector<PropertyGroup> groups(const DeviceInfo &device, Section section,
                              const DeviceScanner::Snapshot *snapshot = nullptr);

// Convenience: everything, in a sensible order, for the report.
QVector<PropertyGroup> allGroups(const DeviceInfo &device,
                                 const DeviceScanner::Snapshot *snapshot = nullptr);

QString sectionTitle(Section section);

// Lines from /proc/interrupts that mention this device or its driver.
QStringList interruptLines(const DeviceInfo &device);

} // namespace DeviceDetail

// Whole-system export.
namespace Report {

struct Options {
    bool includeHidden = false;
    bool includeSysfsAttributes = true;
    bool includeUevent = true;
};

QString toPlainText(const DeviceScanner::Snapshot &snapshot, const SystemProfile &profile,
                    const Options &options = {});

QString toHtml(const DeviceScanner::Snapshot &snapshot, const SystemProfile &profile,
               const Options &options = {});

} // namespace Report
