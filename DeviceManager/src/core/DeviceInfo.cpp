#include "core/DeviceInfo.h"

#include "core/SysfsUtil.h"

namespace {

// Subset of include/linux/ioport.h that is meaningful for PCI BARs.
struct FlagBit { quint64 mask; const char *name; };
const FlagBit kResourceFlags[] = {
    {0x00000100ull, "io"},
    {0x00000200ull, "mem"},
    {0x00000400ull, "irq"},
    {0x00000800ull, "dma"},
    {0x00001000ull, "bus"},
    {0x00002000ull, "prefetchable"},
    {0x00004000ull, "read-only"},
    {0x00008000ull, "cacheable"},
    {0x00020000ull, "shadowable"},
    {0x00040000ull, "size-aligned"},
    {0x00080000ull, "start-aligned"},
    {0x00100000ull, "64-bit"},
    {0x00200000ull, "window"},
    {0x00400000ull, "muxed"},
};

} // namespace

QString DeviceResource::kindName() const
{
    switch (kind) {
    case Memory:   return QStringLiteral("Memory range");
    case IoPort:   return QStringLiteral("I/O range");
    case Irq:      return QStringLiteral("IRQ");
    case Dma:      return QStringLiteral("DMA");
    case BusRange: return QStringLiteral("Bus number range");
    case Other:    break;
    }
    return QStringLiteral("Resource");
}

QString DeviceResource::rangeText() const
{
    if (kind == Irq || kind == Dma)
        return QString::number(start);

    const int digits = (end > 0xffffffffull) ? 16 : 8;
    QString text = QStringLiteral("0x%1 - 0x%2")
                       .arg(start, digits, 16, QLatin1Char('0'))
                       .arg(end, digits, 16, QLatin1Char('0'));
    if (const quint64 n = size(); n > 0)
        text += QStringLiteral("  (%1)").arg(Sysfs::formatBytesShort(n));
    return text;
}

QString DeviceResource::flagsText() const
{
    QStringList names;
    for (const FlagBit &f : kResourceFlags) {
        if (flags & f.mask)
            names << QLatin1String(f.name);
    }
    QString text = QStringLiteral("0x%1").arg(flags, 0, 16);
    if (!names.isEmpty())
        text += QStringLiteral(" [%1]").arg(names.join(QStringLiteral(", ")));
    return text;
}

bool DeviceInfo::isVirtual() const
{
    if (sysPath.startsWith(QLatin1String("/sys/devices/virtual/")))
        return true;
    if (sysPath.startsWith(QLatin1String("/sys/devices/software")))
        return true;
    if (sysPath.startsWith(QLatin1String("/sys/devices/system/")))
        return false; // CPUs and memory nodes are real
    switch (bus) {
    case BusType::Virtual:
        return true;
    default:
        return false;
    }
}

QString DeviceInfo::subtitle() const
{
    QStringList parts;
    if (!classDescription.isEmpty())
        parts << classDescription;
    else if (!subsystem.isEmpty())
        parts << subsystem;

    if (!locationText.isEmpty())
        parts << locationText;

    if (hasDriver)
        parts << QStringLiteral("driver: %1").arg(driver);
    else if (status == DeviceStatus::NoDriver)
        parts << QStringLiteral("no driver bound");

    if (!devNodes.isEmpty())
        parts << devNodes.join(QStringLiteral(", "));

    return parts.join(QStringLiteral("  •  "));
}

QString DeviceInfo::statusSummary() const
{
    if (!statusText.isEmpty())
        return statusText;
    switch (status) {
    case DeviceStatus::Working:
        return QStringLiteral("This device is working properly.");
    case DeviceStatus::NoDriver:
        return QStringLiteral("No kernel driver is bound to this device.");
    case DeviceStatus::Disabled:
        return QStringLiteral("This device is disabled.");
    case DeviceStatus::Error:
        return QStringLiteral("This device reported an error.");
    case DeviceStatus::Informational:
        break;
    }
    return QStringLiteral("This node describes kernel state rather than a physical device.");
}

QString busTypeName(BusType bus)
{
    switch (bus) {
    case BusType::Pci:          return QStringLiteral("PCI / PCI Express");
    case BusType::Usb:          return QStringLiteral("USB");
    case BusType::UsbInterface: return QStringLiteral("USB interface");
    case BusType::Platform:     return QStringLiteral("Platform");
    case BusType::Acpi:         return QStringLiteral("ACPI");
    case BusType::Pnp:          return QStringLiteral("Plug and Play (ISA PnP)");
    case BusType::I2c:          return QStringLiteral("I2C / SMBus");
    case BusType::Spi:          return QStringLiteral("SPI");
    case BusType::Scsi:         return QStringLiteral("SCSI");
    case BusType::Nvme:         return QStringLiteral("NVMe");
    case BusType::Virtio:       return QStringLiteral("Virtio");
    case BusType::Hid:          return QStringLiteral("HID");
    case BusType::Input:        return QStringLiteral("Input");
    case BusType::Block:        return QStringLiteral("Block");
    case BusType::Net:          return QStringLiteral("Network");
    case BusType::Sound:        return QStringLiteral("Sound (ALSA)");
    case BusType::Drm:          return QStringLiteral("DRM / KMS");
    case BusType::Cpu:          return QStringLiteral("CPU");
    case BusType::Hwmon:        return QStringLiteral("Hardware monitoring");
    case BusType::Thermal:      return QStringLiteral("Thermal");
    case BusType::Led:          return QStringLiteral("LED");
    case BusType::Backlight:    return QStringLiteral("Backlight");
    case BusType::PowerSupply:  return QStringLiteral("Power supply");
    case BusType::Tty:          return QStringLiteral("TTY / serial");
    case BusType::Mmc:          return QStringLiteral("MMC / SD");
    case BusType::Serio:        return QStringLiteral("Serio (PS/2)");
    case BusType::Mdio:         return QStringLiteral("MDIO");
    case BusType::Gpio:         return QStringLiteral("GPIO");
    case BusType::Iommu:        return QStringLiteral("IOMMU");
    case BusType::Memory:       return QStringLiteral("Memory");
    case BusType::Machine:      return QStringLiteral("System board");
    case BusType::Virtual:      return QStringLiteral("Virtual");
    case BusType::Unknown:      break;
    }
    return QStringLiteral("Unknown");
}

QString deviceStatusName(DeviceStatus status)
{
    switch (status) {
    case DeviceStatus::Working:       return QStringLiteral("OK");
    case DeviceStatus::NoDriver:      return QStringLiteral("No driver");
    case DeviceStatus::Disabled:      return QStringLiteral("Disabled");
    case DeviceStatus::Error:         return QStringLiteral("Error");
    case DeviceStatus::Informational: return QStringLiteral("Info");
    }
    return QStringLiteral("Unknown");
}
