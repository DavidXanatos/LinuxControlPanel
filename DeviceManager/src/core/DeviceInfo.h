#pragma once

#include "core/Category.h"
#include "core/Edid.h"

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <memory>

// A generic label/value pair used by every detail view in the UI.
struct PropertyItem {
    QString key;
    QString value;
    QString tooltip;

    PropertyItem() = default;
    PropertyItem(QString k, QString v, QString tip = {})
        : key(std::move(k)), value(std::move(v)), tooltip(std::move(tip))
    {
    }
};

struct PropertyGroup {
    QString title;
    QVector<PropertyItem> items;

    void add(const QString &key, const QString &value, const QString &tooltip = {})
    {
        if (!value.isEmpty())
            items.append(PropertyItem(key, value, tooltip));
    }
    // Adds even when empty, showing a placeholder instead.
    void addAlways(const QString &key, const QString &value, const QString &tooltip = {})
    {
        items.append(PropertyItem(key, value.isEmpty() ? QStringLiteral("—") : value, tooltip));
    }
    bool isEmpty() const { return items.isEmpty(); }
};

// Which kernel bus the device sits on. Drives naming and classification.
enum class BusType {
    Unknown,
    Pci,
    Usb,
    UsbInterface,
    Platform,
    Acpi,
    Pnp,
    I2c,
    Spi,
    Scsi,
    Nvme,
    Virtio,
    Hid,
    Input,
    Block,
    Net,
    Sound,
    Drm,
    Cpu,
    Hwmon,
    Thermal,
    Led,
    Backlight,
    PowerSupply,
    Tty,
    Mmc,
    Serio,
    Mdio,
    Gpio,
    Iommu,
    Memory,
    Machine,
    Virtual,
};

enum class DeviceStatus {
    Working,      // driver bound, nothing to report
    NoDriver,     // hardware present, no driver bound  -> the "!" case
    Disabled,     // administratively off
    Error,        // driver reports a fault
    Informational // pseudo/virtual nodes
};

// One decoded entry from a PCI "resource" file (or a synthesised IRQ entry).
struct DeviceResource {
    enum Kind { Memory, IoPort, Irq, Dma, BusRange, Other };

    Kind kind = Other;
    int index = -1;
    quint64 start = 0;
    quint64 end = 0;
    quint64 flags = 0;
    QString note;

    quint64 size() const { return end >= start ? (end - start + 1) : 0; }
    QString kindName() const;
    QString rangeText() const;
    QString flagsText() const;
};

// Everything known about one device. Shared between the tree arrangements, so
// the same device object can appear under several parents without duplication.
struct DeviceInfo {
    // --- identity ------------------------------------------------------
    QString sysPath;       // /sys/devices/pci0000:00/0000:00:02.0
    QString parentSysPath; // nearest ancestor that is itself a device
    QString kernelName;    // basename of sysPath
    QString subsystem;     // pci, usb, platform, input, ...
    BusType bus = BusType::Unknown;
    Category category = Category::Unknown;

    // --- naming --------------------------------------------------------
    QString displayName;       // best human-readable caption
    QString vendorName;        // "Intel Corporation"
    QString modelName;         // "82540EM Gigabit Ethernet Controller"
    QString subsystemName;     // OEM board name from the subsystem ids
    QString classDescription;  // "Ethernet controller"
    QString serial;
    QString revision;
    QString locationText;      // "PCI bus 0, device 2, function 0"
    QString hardwareId;        // canonical id string, e.g. "PCI\\VEN_8086&DEV_100E"

    // --- driver --------------------------------------------------------
    QString driver;      // bound driver name
    QString driverPath;  // /sys/bus/pci/drivers/e1000
    QString moduleName;  // kernel module backing the driver
    QString modalias;
    bool hasDriver = false;

    // --- kernel objects -------------------------------------------------
    QStringList devNodes;   // /dev/... entries this device owns
    QStringList classLinks; // "net/eth0", "block/sda", ... found beneath it
    QStringList sysfsLinks; // interesting symlinks (iommu_group, ...)

    // --- status ---------------------------------------------------------
    DeviceStatus status = DeviceStatus::Informational;
    QString statusText;

    // --- raw data -------------------------------------------------------
    QMap<QString, QString> attrs;   // scalar attributes of sysPath itself
    QMap<QString, QString> uevent;  // parsed key=value pairs from uevent
    QVector<DeviceResource> resources;
    int irq = -1;

    // --- bus specifics --------------------------------------------------
    // PCI
    QString pciSlot; // 0000:00:02.0
    quint16 pciVendorId = 0, pciDeviceId = 0;
    quint16 pciSubVendorId = 0, pciSubDeviceId = 0;
    quint32 pciClassCode = 0;
    // USB
    quint16 usbVendorId = 0, usbProductId = 0;
    QString usbSpeed, usbVersion, usbMaxPower;
    quint8 usbDeviceClass = 0, usbDeviceSubClass = 0, usbDeviceProtocol = 0;
    int usbNumInterfaces = 0;
    // Monitor
    std::shared_ptr<EdidInfo> edid;

    // --- derived helpers ------------------------------------------------
    QString attr(const QString &name) const { return attrs.value(name); }
    bool isVirtual() const;
    // Short one-line subtitle for the tree/summary pane.
    QString subtitle() const;
    QString statusSummary() const;
    // A stable identity used to restore selection across a rescan.
    QString persistentKey() const { return sysPath; }
};

using DevicePtr = std::shared_ptr<DeviceInfo>;

QString busTypeName(BusType bus);
QString deviceStatusName(DeviceStatus status);
