#include "core/Category.h"

#include <algorithm>

namespace {

// order 0 keeps "Computer" pinned to the top; everything else sorts by title
// like the real Device Manager does.
const CategoryMeta kMeta[] = {
    {Category::Computer, QStringLiteral("Computer"),
     QStringLiteral("computer;computer-symbolic"), QStringLiteral("#3b6ea5"), QLatin1Char('C'), 0,
     QStringLiteral("The machine itself, as reported by DMI/SMBIOS.")},

    {Category::Processors, QStringLiteral("Processors"),
     QString(), QStringLiteral("#7b5ea7"), QLatin1Char('P'), 10,
     QStringLiteral("Logical CPUs exposed by the kernel.")},

    {Category::Memory, QStringLiteral("Memory devices"),
     QString(), QStringLiteral("#7b5ea7"),
     QLatin1Char('M'), 10, QStringLiteral("RAM modules and memory controllers.")},

    {Category::Firmware, QStringLiteral("Firmware"),
     QString(), QStringLiteral("#8a8a8a"),
     QLatin1Char('F'), 10, QStringLiteral("Platform firmware, EFI variables and DMI tables.")},

    {Category::DisplayAdapters, QStringLiteral("Display adapters"),
     QStringLiteral("video-display;preferences-desktop-display"), QStringLiteral("#2e8b7a"),
     QLatin1Char('V'), 10, QStringLiteral("GPUs and other display controllers.")},

    {Category::Monitors, QStringLiteral("Monitors"),
     QStringLiteral("video-display;preferences-desktop-display"), QStringLiteral("#2e8b7a"),
     QLatin1Char('D'), 10, QStringLiteral("Connected panels, identified from their EDID.")},

    {Category::StorageControllers, QStringLiteral("Storage controllers"),
     QStringLiteral("drive-harddisk;media-flash"), QStringLiteral("#b07d3a"), QLatin1Char('S'), 10,
     QStringLiteral("SATA/AHCI, NVMe, SCSI and RAID host controllers.")},

    {Category::DiskDrives, QStringLiteral("Disk drives"),
     QStringLiteral("drive-harddisk"), QStringLiteral("#b07d3a"), QLatin1Char('H'), 10,
     QStringLiteral("Whole block devices.")},

    {Category::CdromDrives, QStringLiteral("DVD/CD-ROM drives"),
     QStringLiteral("drive-optical;media-optical"), QStringLiteral("#b07d3a"), QLatin1Char('O'), 10,
     QStringLiteral("Optical drives.")},

    {Category::StorageVolumes, QStringLiteral("Storage volumes"),
     QStringLiteral("drive-partition;drive-harddisk"), QStringLiteral("#b07d3a"),
     QLatin1Char('L'), 10, QStringLiteral("Partitions and device-mapper volumes.")},

    {Category::NetworkAdapters, QStringLiteral("Network adapters"),
     QStringLiteral("network-wired;network-card"), QStringLiteral("#3b6ea5"), QLatin1Char('N'), 10,
     QStringLiteral("Wired network interfaces and their controllers.")},

    {Category::Wireless, QStringLiteral("Wireless adapters"),
     QStringLiteral("network-wireless"), QStringLiteral("#3b6ea5"), QLatin1Char('W'), 10,
     QStringLiteral("Wi-Fi and other radio network interfaces.")},

    {Category::Bluetooth, QStringLiteral("Bluetooth"),
     QStringLiteral("bluetooth"), QStringLiteral("#3b6ea5"), QLatin1Char('B'), 10,
     QStringLiteral("Bluetooth host controllers and paired transports.")},

    {Category::Modems, QStringLiteral("Modems"),
     QStringLiteral("modem;network-wired"), QStringLiteral("#3b6ea5"), QLatin1Char('M'), 10,
     QStringLiteral("WWAN and dial-up modems.")},

    {Category::AudioDevices, QStringLiteral("Audio inputs and outputs"),
     QStringLiteral("audio-card;audio-speakers"), QStringLiteral("#a84f6e"), QLatin1Char('A'), 10,
     QStringLiteral("ALSA cards, codecs, and PCM endpoints.")},

    {Category::MultimediaControllers, QStringLiteral("Sound, video and game controllers"),
     QString(), QStringLiteral("#a84f6e"),
     QLatin1Char('G'), 10, QStringLiteral("Multimedia bus controllers.")},

    {Category::Cameras, QStringLiteral("Cameras"),
     QStringLiteral("camera-web;camera-photo"), QStringLiteral("#a84f6e"), QLatin1Char('C'), 10,
     QStringLiteral("Video capture devices (V4L2) and MIPI sensors.")},

    {Category::HumanInterfaceDevices, QStringLiteral("Human interface devices"),
     QStringLiteral("input-tablet;input-gaming"), QStringLiteral("#4f7a3a"), QLatin1Char('H'), 10,
     QStringLiteral("HID transports, touchpads, touchscreens and sensors.")},

    {Category::Keyboards, QStringLiteral("Keyboards"),
     QStringLiteral("input-keyboard"), QStringLiteral("#4f7a3a"), QLatin1Char('K'), 10,
     QStringLiteral("Keyboard input devices.")},

    {Category::MiceAndPointing, QStringLiteral("Mice and other pointing devices"),
     QStringLiteral("input-mouse"), QStringLiteral("#4f7a3a"), QLatin1Char('M'), 10,
     QStringLiteral("Mice, trackballs and pointer devices.")},

    {Category::UsbControllers, QStringLiteral("USB controllers"),
     QStringLiteral("drive-removable-media-usb;usb-receiver"), QStringLiteral("#5a6acf"),
     QLatin1Char('U'), 10, QStringLiteral("xHCI/EHCI/UHCI host controllers and root hubs.")},

    {Category::UsbHubs, QStringLiteral("USB hubs"),
     QStringLiteral("usb-receiver;drive-removable-media-usb"), QStringLiteral("#5a6acf"),
     QLatin1Char('B'), 10, QStringLiteral("Internal and external USB hubs.")},

    {Category::UsbDevices, QStringLiteral("USB devices"),
     QStringLiteral("drive-removable-media-usb"), QStringLiteral("#5a6acf"), QLatin1Char('S'), 10,
     QStringLiteral("Peripherals attached over USB.")},

    {Category::I2cBuses, QStringLiteral("I2C and SMBus"),
     QString(), QStringLiteral("#8a6d3b"), QLatin1Char('I'), 10,
     QStringLiteral("I2C/SMBus adapters and the clients on them.")},

    {Category::SpiBuses, QStringLiteral("SPI buses"),
     QString(), QStringLiteral("#8a6d3b"), QLatin1Char('S'), 10,
     QStringLiteral("SPI masters and attached slaves.")},

    {Category::SerialPorts, QStringLiteral("Ports (COM & LPT)"),
     QString(), QStringLiteral("#8a6d3b"), QLatin1Char('T'), 10,
     QStringLiteral("Serial ports and TTY devices.")},

    {Category::ParallelPorts, QStringLiteral("Parallel ports"),
     QString(), QStringLiteral("#8a6d3b"), QLatin1Char('L'), 10,
     QStringLiteral("IEEE-1284 parallel ports.")},

    {Category::Printers, QStringLiteral("Print queues"),
     QStringLiteral("printer"), QStringLiteral("#8a6d3b"), QLatin1Char('P'), 10,
     QStringLiteral("Printer class devices.")},

    {Category::Batteries, QStringLiteral("Batteries"),
     QStringLiteral("battery"), QStringLiteral("#4f7a3a"), QLatin1Char('B'), 10,
     QStringLiteral("Batteries, AC adapters and UPS units.")},

    {Category::Sensors, QStringLiteral("Sensors"),
     QStringLiteral("sensors-applet;temperature-symbolic"), QStringLiteral("#c07a2a"),
     QLatin1Char('S'), 10, QStringLiteral("Voltage, fan, temperature and IIO sensors.")},

    {Category::Thermal, QStringLiteral("Thermal and cooling"),
     QStringLiteral("temperature-symbolic;sensors-applet"), QStringLiteral("#c07a2a"),
     QLatin1Char('T'), 10, QStringLiteral("Thermal zones and cooling devices.")},

    {Category::Leds, QStringLiteral("LEDs and backlight"),
     QStringLiteral("display-brightness;preferences-desktop-display"), QStringLiteral("#c07a2a"),
     QLatin1Char('L'), 10, QStringLiteral("Indicator LEDs and backlight controls.")},

    {Category::Gpio, QStringLiteral("GPIO controllers"),
     QString(), QStringLiteral("#8a6d3b"), QLatin1Char('G'), 10,
     QStringLiteral("General purpose I/O banks.")},

    {Category::PciBridges, QStringLiteral("PCI bridges and root ports"),
     QString(), QStringLiteral("#6a6a8a"), QLatin1Char('B'), 10,
     QStringLiteral("Host bridges, PCIe root ports and switches.")},

    {Category::VirtioDevices, QStringLiteral("Virtio devices"),
     QString(), QStringLiteral("#4a7f9c"), QLatin1Char('V'), 10,
     QStringLiteral("Paravirtualised devices provided by the hypervisor.")},

    {Category::PlatformDevices, QStringLiteral("Platform devices"),
     QString(), QStringLiteral("#6a6a8a"), QLatin1Char('P'), 10,
     QStringLiteral("Devices wired directly into the SoC/board.")},

    {Category::AcpiDevices, QStringLiteral("ACPI devices"),
     QString(), QStringLiteral("#6a6a8a"), QLatin1Char('A'), 10,
     QStringLiteral("Objects enumerated from the ACPI namespace.")},

    {Category::SystemDevices, QStringLiteral("System devices"),
     QString(), QStringLiteral("#6a6a8a"), QLatin1Char('Y'), 10,
     QStringLiteral("Timers, DMA, IOMMU, PNP and other core plumbing.")},

    {Category::Iommu, QStringLiteral("IOMMU"),
     QString(), QStringLiteral("#6a6a8a"), QLatin1Char('I'), 10,
     QStringLiteral("IOMMU units and their device groups.")},

    {Category::SecurityDevices, QStringLiteral("Security devices"),
     QStringLiteral("security-high;auth-smartcard"), QStringLiteral("#8a4f4f"), QLatin1Char('S'),
     10, QStringLiteral("TPMs, smartcard readers and crypto accelerators.")},

    {Category::SoftwareDevices, QStringLiteral("Software devices"),
     QStringLiteral("applications-system;system-run"), QStringLiteral("#8a8a8a"), QLatin1Char('S'),
     10, QStringLiteral("Purely virtual devices with no hardware behind them.")},

    {Category::Unknown, QStringLiteral("Other devices"),
     QStringLiteral("dialog-question;unknown"), QStringLiteral("#b0863a"), QLatin1Char('?'), 90,
     QStringLiteral("Devices this tool could not classify.")},
};

static_assert(sizeof(kMeta) / sizeof(kMeta[0]) == static_cast<size_t>(Category::CategoryCount),
              "kMeta must have one entry per Category");

} // namespace

const CategoryMeta &categoryMeta(Category c)
{
    const auto i = static_cast<size_t>(c);
    if (i >= static_cast<size_t>(Category::CategoryCount))
        return kMeta[static_cast<size_t>(Category::Unknown)];
    return kMeta[i];
}

const QVector<Category> &orderedCategories()
{
    static const QVector<Category> ordered = [] {
        QVector<Category> v;
        for (int i = 0; i < static_cast<int>(Category::CategoryCount); ++i)
            v.append(static_cast<Category>(i));
        std::stable_sort(v.begin(), v.end(), [](Category a, Category b) {
            const CategoryMeta &ma = categoryMeta(a);
            const CategoryMeta &mb = categoryMeta(b);
            if (ma.order != mb.order)
                return ma.order < mb.order;
            return ma.title.localeAwareCompare(mb.title) < 0;
        });
        return v;
    }();
    return ordered;
}

QString categoryKey(Category c)
{
    return QStringLiteral("cat:") + QString::number(static_cast<int>(c));
}
