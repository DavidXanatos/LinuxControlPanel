#pragma once

#include "core/DeviceInfo.h"

#include <QSet>
#include <QStringList>

// Turns a bare sysfs directory into a named, categorised device.
//
// Split into three stages so the scanner can do the cheap work first and the
// tree-dependent refinement afterwards:
//   1. identifyBus()  - decide which kernel bus this is
//   2. describe()     - resolve vendor/model/class names and the location string
//   3. categorise()   - pick the Device Manager folder, using descendant info
namespace Classifier {

BusType identifyBus(const DeviceInfo &d);

void describe(DeviceInfo &d);

// descendantSubsystems / descendantTags carry information from child class
// devices (a PCI NIC is only recognisable as wireless because of its child).
Category categorise(const DeviceInfo &d, const QSet<QString> &descendantSubsystems,
                    const QSet<QString> &descendantTags);

// True for kernel plumbing that the default view hides, mirroring the
// "Show hidden devices" switch in Device Manager.
bool isPlumbing(const DeviceInfo &d);

void determineStatus(DeviceInfo &d);

// Human readable ACPI/PNP hardware id, e.g. PNP0303 -> "IBM enhanced keyboard".
QString describePnpId(const QString &id);

// Tests bit `bit` in a sysfs input capability bitmask ("0 0 20000 ...").
bool testCapabilityBit(const QString &mask, int bit);

} // namespace Classifier
