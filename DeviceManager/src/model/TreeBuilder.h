#pragma once

#include "core/DeviceScanner.h"
#include "core/SystemProfile.h"
#include "model/TreeItem.h"

#include <memory>

// Arranges one scan result into the different views the UI offers. The Windows
// Device Manager has "Devices by type", "Devices by connection" and "Resources
// by type"; the bus view is the Linux-specific addition.
namespace TreeBuilder {

enum class ViewMode {
    ByType,       // category folders, flat inside  (the default)
    ByConnection, // the real sysfs parent/child topology
    ByBus,        // grouped by kernel subsystem
    ByResource,   // grouped by IRQ / memory / I/O range
};

struct Options {
    ViewMode mode = ViewMode::ByType;
    bool showHidden = false; // include kernel plumbing
    bool problemsOnly = false;
};

std::unique_ptr<TreeItem> build(const DeviceScanner::Snapshot &snapshot,
                                const SystemProfile &profile, const Options &options);

QString viewModeName(ViewMode mode);

} // namespace TreeBuilder
