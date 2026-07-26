#pragma once

#include <QChar>
#include <QString>
#include <QVector>

// Device Manager style grouping. These mirror the Windows "setup class" folders
// where a sensible Linux equivalent exists, and add a few Linux-only groups.
enum class Category {
    Computer,
    Processors,
    Memory,
    Firmware,
    DisplayAdapters,
    Monitors,
    StorageControllers,
    DiskDrives,
    CdromDrives,
    StorageVolumes,
    NetworkAdapters,
    Wireless,
    Bluetooth,
    Modems,
    AudioDevices,
    MultimediaControllers,
    Cameras,
    HumanInterfaceDevices,
    Keyboards,
    MiceAndPointing,
    UsbControllers,
    UsbHubs,
    UsbDevices,
    I2cBuses,
    SpiBuses,
    SerialPorts,
    ParallelPorts,
    Printers,
    Batteries,
    Sensors,
    Thermal,
    Leds,
    Gpio,
    PciBridges,
    VirtioDevices,
    PlatformDevices,
    AcpiDevices,
    SystemDevices,
    Iommu,
    SecurityDevices,
    SoftwareDevices,
    Unknown,

    CategoryCount
};

struct CategoryMeta {
    Category category;
    QString title;      // folder caption
    QString themeIcons; // ';'-separated freedesktop icon-name candidates
    QString accent;     // #rrggbb used by the generated fallback icon
    QChar glyph;        // letter drawn on the generated fallback icon
    int order;          // ordering hint; ties broken by title
    QString blurb;      // one-line explanation of the group
};

const CategoryMeta &categoryMeta(Category c);

inline QString categoryTitle(Category c) { return categoryMeta(c).title; }

// All categories, already sorted the way the tree should present them.
const QVector<Category> &orderedCategories();

// Round-trip helper used to persist the expanded/selected state.
QString categoryKey(Category c);
