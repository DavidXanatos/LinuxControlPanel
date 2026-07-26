#include "core/Classifier.h"

#include "core/HwIds.h"
#include "core/SysfsUtil.h"

#include <QHash>
#include <QRegularExpression>

namespace Classifier {
namespace {

// ---------------------------------------------------------------- bus mapping

BusType busFromSubsystem(const QString &subsystem)
{
    static const QHash<QString, BusType> map = {
        {QStringLiteral("pci"), BusType::Pci},
        // pci_bus / pci_express are class views of a bus segment, not PCI
        // functions; treating them as PCI would make them look like devices with
        // vendor 0000 and no driver.
        {QStringLiteral("pci_express"), BusType::Unknown},
        {QStringLiteral("usb"), BusType::Usb},
        {QStringLiteral("platform"), BusType::Platform},
        {QStringLiteral("acpi"), BusType::Acpi},
        {QStringLiteral("pnp"), BusType::Pnp},
        {QStringLiteral("i2c"), BusType::I2c},
        {QStringLiteral("i2c-dev"), BusType::I2c},
        {QStringLiteral("spi"), BusType::Spi},
        {QStringLiteral("spi_master"), BusType::Spi},
        {QStringLiteral("spi_slave"), BusType::Spi},
        {QStringLiteral("scsi"), BusType::Scsi},
        {QStringLiteral("scsi_host"), BusType::Scsi},
        {QStringLiteral("scsi_device"), BusType::Scsi},
        {QStringLiteral("scsi_disk"), BusType::Scsi},
        {QStringLiteral("scsi_generic"), BusType::Scsi},
        {QStringLiteral("nvme"), BusType::Nvme},
        {QStringLiteral("nvme-subsystem"), BusType::Nvme},
        {QStringLiteral("virtio"), BusType::Virtio},
        {QStringLiteral("hid"), BusType::Hid},
        {QStringLiteral("input"), BusType::Input},
        {QStringLiteral("block"), BusType::Block},
        {QStringLiteral("net"), BusType::Net},
        {QStringLiteral("sound"), BusType::Sound},
        {QStringLiteral("drm"), BusType::Drm},
        {QStringLiteral("graphics"), BusType::Drm},
        {QStringLiteral("cpu"), BusType::Cpu},
        {QStringLiteral("hwmon"), BusType::Hwmon},
        {QStringLiteral("thermal"), BusType::Thermal},
        {QStringLiteral("leds"), BusType::Led},
        {QStringLiteral("backlight"), BusType::Backlight},
        {QStringLiteral("power_supply"), BusType::PowerSupply},
        {QStringLiteral("tty"), BusType::Tty},
        {QStringLiteral("serial"), BusType::Tty},
        {QStringLiteral("serial-base"), BusType::Tty},
        {QStringLiteral("mmc"), BusType::Mmc},
        {QStringLiteral("mmc_host"), BusType::Mmc},
        {QStringLiteral("sdio"), BusType::Mmc},
        {QStringLiteral("serio"), BusType::Serio},
        {QStringLiteral("mdio_bus"), BusType::Mdio},
        {QStringLiteral("gpio"), BusType::Gpio},
        {QStringLiteral("iommu"), BusType::Iommu},
        {QStringLiteral("memory"), BusType::Memory},
        {QStringLiteral("dmi"), BusType::Machine},
    };
    return map.value(subsystem, BusType::Unknown);
}

// -------------------------------------------------------- ACPI / PNP hardware ids

// The well-known ids that make "System devices" readable. Anything not listed
// falls back to the pnp.ids vendor prefix.
const QHash<QString, QString> &pnpDescriptions()
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("PNP0000"), QStringLiteral("AT interrupt controller")},
        {QStringLiteral("PNP0100"), QStringLiteral("AT system timer")},
        {QStringLiteral("PNP0103"), QStringLiteral("High precision event timer (HPET)")},
        {QStringLiteral("PNP0200"), QStringLiteral("AT DMA controller")},
        {QStringLiteral("PNP0300"), QStringLiteral("IBM PC/XT keyboard controller")},
        {QStringLiteral("PNP0303"), QStringLiteral("IBM enhanced (101/102-key) keyboard controller")},
        {QStringLiteral("PNP0400"), QStringLiteral("Standard LPT printer port")},
        {QStringLiteral("PNP0401"), QStringLiteral("ECP printer port")},
        {QStringLiteral("PNP0501"), QStringLiteral("16550A-compatible serial port")},
        {QStringLiteral("PNP0700"), QStringLiteral("PC standard floppy disk controller")},
        {QStringLiteral("PNP0800"), QStringLiteral("AT-style speaker")},
        {QStringLiteral("PNP0A03"), QStringLiteral("PCI bus")},
        {QStringLiteral("PNP0A05"), QStringLiteral("Generic container device")},
        {QStringLiteral("PNP0A06"), QStringLiteral("Generic container device")},
        {QStringLiteral("PNP0A08"), QStringLiteral("PCI Express root bridge")},
        {QStringLiteral("PNP0B00"), QStringLiteral("AT real-time clock")},
        {QStringLiteral("PNP0C01"), QStringLiteral("System board memory resources")},
        {QStringLiteral("PNP0C02"), QStringLiteral("Motherboard resources")},
        {QStringLiteral("PNP0C04"), QStringLiteral("Math coprocessor")},
        {QStringLiteral("PNP0C08"), QStringLiteral("ACPI core hardware")},
        {QStringLiteral("PNP0C09"), QStringLiteral("ACPI embedded controller")},
        {QStringLiteral("PNP0C0A"), QStringLiteral("ACPI control method battery")},
        {QStringLiteral("PNP0C0B"), QStringLiteral("ACPI fan")},
        {QStringLiteral("PNP0C0C"), QStringLiteral("ACPI power button")},
        {QStringLiteral("PNP0C0D"), QStringLiteral("ACPI lid switch")},
        {QStringLiteral("PNP0C0E"), QStringLiteral("ACPI sleep button")},
        {QStringLiteral("PNP0C0F"), QStringLiteral("PCI interrupt link device")},
        {QStringLiteral("PNP0C14"), QStringLiteral("Windows Management Instrumentation device")},
        {QStringLiteral("PNP0F03"), QStringLiteral("PS/2-style mouse")},
        {QStringLiteral("PNP0F13"), QStringLiteral("PS/2 mouse port")},
        {QStringLiteral("ACPI0003"), QStringLiteral("AC adapter")},
        {QStringLiteral("ACPI0007"), QStringLiteral("ACPI processor")},
        {QStringLiteral("ACPI000C"), QStringLiteral("Processor aggregator")},
        {QStringLiteral("ACPI000E"), QStringLiteral("Time and alarm device")},
        {QStringLiteral("ACPI0010"), QStringLiteral("Processor container")},
        {QStringLiteral("INT0800"), QStringLiteral("Firmware hub / SPI flash")},
        {QStringLiteral("INT3F0D"), QStringLiteral("Motherboard resources")},
        {QStringLiteral("LNXSYSTM"), QStringLiteral("ACPI system root")},
        {QStringLiteral("LNXSYBUS"), QStringLiteral("ACPI system bus")},
        {QStringLiteral("LNXCPU"), QStringLiteral("ACPI processor object")},
        {QStringLiteral("LNXPWRBN"), QStringLiteral("Power button (fixed feature)")},
        {QStringLiteral("LNXSLPBN"), QStringLiteral("Sleep button (fixed feature)")},
        {QStringLiteral("LNXTHERM"), QStringLiteral("ACPI thermal zone")},
        {QStringLiteral("LNXPOWER"), QStringLiteral("ACPI power resource")},
        {QStringLiteral("LNXVIDEO"), QStringLiteral("ACPI video / display output")},
        {QStringLiteral("LNXIOBAY"), QStringLiteral("Removable drive bay")},
        {QStringLiteral("LNXMEM"), QStringLiteral("ACPI memory device")},
    };
    return map;
}

// ------------------------------------------------------------------ PCI naming

QString pciSlotLocation(const QString &slot)
{
    // slot looks like "0000:00:1f.3"
    static const QRegularExpression re(
        QStringLiteral("^([0-9a-fA-F]{4}):([0-9a-fA-F]{2}):([0-9a-fA-F]{2})\\.([0-7])$"));
    const auto m = re.match(slot);
    if (!m.hasMatch())
        return {};

    const uint domain = m.captured(1).toUInt(nullptr, 16);
    const uint busNum = m.captured(2).toUInt(nullptr, 16);
    const uint dev = m.captured(3).toUInt(nullptr, 16);
    const uint func = m.captured(4).toUInt();

    QString text = QStringLiteral("PCI bus %1, device %2, function %3").arg(busNum).arg(dev).arg(func);
    if (domain != 0)
        text.prepend(QStringLiteral("Domain %1, ").arg(domain));
    return text;
}

void describePci(DeviceInfo &d)
{
    d.pciSlot = d.kernelName;
    d.pciVendorId = static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("vendor")));
    d.pciDeviceId = static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("device")));
    d.pciSubVendorId =
        static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("subsystem_vendor")));
    d.pciSubDeviceId =
        static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("subsystem_device")));
    d.pciClassCode = static_cast<quint32>(Sysfs::readNumber(d.sysPath, QStringLiteral("class")));

    const HwIds &ids = HwIds::instance();
    d.vendorName = ids.pciVendor(d.pciVendorId);
    d.modelName = ids.pciDevice(d.pciVendorId, d.pciDeviceId);
    d.classDescription = ids.pciClass(d.pciClassCode);
    d.subsystemName =
        ids.pciSubsystem(d.pciVendorId, d.pciDeviceId, d.pciSubVendorId, d.pciSubDeviceId);

    const QString rev = d.attr(QStringLiteral("revision"));
    if (!rev.isEmpty() && rev != QStringLiteral("0x00"))
        d.revision = rev;

    // Naming follows lspci: fall back to the raw ids when the tables do not
    // cover the device (QEMU's 1234:1111 VGA is a common example).
    const QString idPair = QStringLiteral("%1:%2")
                               .arg(d.pciVendorId, 4, 16, QLatin1Char('0'))
                               .arg(d.pciDeviceId, 4, 16, QLatin1Char('0'));
    if (d.vendorName.isEmpty() && d.modelName.isEmpty()) {
        d.displayName = QStringLiteral("%1 [%2]")
                            .arg(d.classDescription.isEmpty()
                                     ? QStringLiteral("Unknown device")
                                     : d.classDescription,
                                 idPair);
        d.vendorName = QStringLiteral("Unknown (vendor ID 0x%1 is not in pci.ids)")
                           .arg(d.pciVendorId, 4, 16, QLatin1Char('0'));
    } else {
        if (d.vendorName.isEmpty())
            d.vendorName = QStringLiteral("Unknown vendor 0x%1")
                               .arg(d.pciVendorId, 4, 16, QLatin1Char('0'));
        if (d.modelName.isEmpty())
            d.modelName = QStringLiteral("Device %1").arg(d.pciDeviceId, 4, 16, QLatin1Char('0'));
        d.displayName = QStringLiteral("%1 %2").arg(d.vendorName, d.modelName);
    }
    d.locationText = pciSlotLocation(d.pciSlot);
    d.hardwareId = QStringLiteral("PCI\\VEN_%1&DEV_%2&SUBSYS_%3%4&REV_%5")
                       .arg(d.pciVendorId, 4, 16, QLatin1Char('0'))
                       .arg(d.pciDeviceId, 4, 16, QLatin1Char('0'))
                       .arg(d.pciSubDeviceId, 4, 16, QLatin1Char('0'))
                       .arg(d.pciSubVendorId, 4, 16, QLatin1Char('0'))
                       .arg(Sysfs::readNumber(d.sysPath, QStringLiteral("revision")), 2, 16,
                            QLatin1Char('0'))
                       .toUpper();

    bool haveIrq = false;
    const auto irq = Sysfs::readNumber(d.sysPath, QStringLiteral("irq"), &haveIrq);
    if (haveIrq && irq > 0)
        d.irq = static_cast<int>(irq);
}

// ------------------------------------------------------------------ USB naming

QString usbSpeedText(const QString &speed)
{
    // sysfs reports the negotiated speed in Mbit/s.
    static const QHash<QString, QString> names = {
        {QStringLiteral("1.5"), QStringLiteral("1.5 Mbit/s (Low Speed, USB 1.0)")},
        {QStringLiteral("12"), QStringLiteral("12 Mbit/s (Full Speed, USB 1.1)")},
        {QStringLiteral("480"), QStringLiteral("480 Mbit/s (High Speed, USB 2.0)")},
        {QStringLiteral("5000"), QStringLiteral("5 Gbit/s (SuperSpeed, USB 3.0)")},
        {QStringLiteral("10000"), QStringLiteral("10 Gbit/s (SuperSpeed+, USB 3.1 Gen 2)")},
        {QStringLiteral("20000"), QStringLiteral("20 Gbit/s (SuperSpeed+, USB 3.2 Gen 2x2)")},
        {QStringLiteral("40000"), QStringLiteral("40 Gbit/s (USB4)")},
    };
    const QString known = names.value(speed);
    if (!known.isEmpty())
        return known;
    return speed.isEmpty() ? QString() : QStringLiteral("%1 Mbit/s").arg(speed);
}

void describeUsbDevice(DeviceInfo &d)
{
    d.usbVendorId = static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("idVendor")));
    d.usbProductId = static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("idProduct")));
    d.usbDeviceClass =
        static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bDeviceClass")));
    d.usbDeviceSubClass =
        static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bDeviceSubClass")));
    d.usbDeviceProtocol =
        static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bDeviceProtocol")));
    d.usbNumInterfaces =
        static_cast<int>(Sysfs::readNumber(d.sysPath, QStringLiteral("bNumInterfaces")));
    d.usbSpeed = usbSpeedText(d.attr(QStringLiteral("speed")));
    d.usbVersion = d.attr(QStringLiteral("version")).trimmed();
    d.usbMaxPower = d.attr(QStringLiteral("bMaxPower"));
    d.serial = d.attr(QStringLiteral("serial"));

    const HwIds &ids = HwIds::instance();
    // Strings from the descriptor beat the static table when present.
    d.vendorName = d.attr(QStringLiteral("manufacturer"));
    if (d.vendorName.isEmpty())
        d.vendorName = ids.usbVendor(d.usbVendorId);
    d.modelName = d.attr(QStringLiteral("product"));
    if (d.modelName.isEmpty())
        d.modelName = ids.usbProduct(d.usbVendorId, d.usbProductId);

    d.classDescription = ids.usbClass(d.usbDeviceClass);
    if (d.classDescription.isEmpty())
        d.classDescription = QStringLiteral("USB device");
    // Class 0 means "see the interface descriptors".
    if (d.usbDeviceClass == 0)
        d.classDescription = QStringLiteral("USB composite device");

    QString name = d.modelName;
    if (name.isEmpty() && !d.vendorName.isEmpty())
        name = QStringLiteral("%1 device").arg(d.vendorName);
    if (name.isEmpty())
        name = QStringLiteral("USB device %1:%2")
                   .arg(d.usbVendorId, 4, 16, QLatin1Char('0'))
                   .arg(d.usbProductId, 4, 16, QLatin1Char('0'));
    else if (!d.vendorName.isEmpty()
             && !name.startsWith(d.vendorName.section(QLatin1Char(' '), 0, 0),
                                 Qt::CaseInsensitive))
        name = QStringLiteral("%1 %2").arg(d.vendorName, name);
    d.displayName = name;

    const QString busnum = d.attr(QStringLiteral("busnum"));
    const QString devnum = d.attr(QStringLiteral("devnum"));
    const QString devpath = d.attr(QStringLiteral("devpath"));
    if (!busnum.isEmpty())
        d.locationText = QStringLiteral("USB bus %1, port %2, address %3")
                             .arg(busnum, devpath.isEmpty() ? QStringLiteral("-") : devpath, devnum);

    d.hardwareId = QStringLiteral("USB\\VID_%1&PID_%2")
                       .arg(d.usbVendorId, 4, 16, QLatin1Char('0'))
                       .arg(d.usbProductId, 4, 16, QLatin1Char('0'))
                       .toUpper();
}

void describeUsbInterface(DeviceInfo &d)
{
    const auto cls = static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bInterfaceClass")));
    const auto sub = static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bInterfaceSubClass")));
    const auto proto = static_cast<quint8>(Sysfs::readNumber(d.sysPath, QStringLiteral("bInterfaceProtocol")));
    d.usbDeviceClass = cls;
    d.usbDeviceSubClass = sub;
    d.usbDeviceProtocol = proto;

    const HwIds &ids = HwIds::instance();
    QString clsName = ids.usbClass(cls);
    if (clsName.isEmpty())
        clsName = QStringLiteral("Class 0x%1").arg(cls, 2, 16, QLatin1Char('0'));
    const QString subName = ids.usbSubClass(cls, sub);

    d.classDescription = ids.usbInterfaceDescription(cls, sub, proto);
    d.displayName = QStringLiteral("Interface %1: %2")
                        .arg(d.attr(QStringLiteral("bInterfaceNumber")), clsName);
    if (!subName.isEmpty() && subName != clsName)
        d.displayName += QStringLiteral(" / %1").arg(subName);
    d.locationText = QStringLiteral("Interface %1 of %2")
                         .arg(d.attr(QStringLiteral("bInterfaceNumber")),
                              d.kernelName.section(QLatin1Char(':'), 0, 0));
}

// ------------------------------------------------------------ other bus naming

void describeAcpiOrPnp(DeviceInfo &d)
{
    // ACPI nodes are named "LNXPWRBN:00"; PNP nodes "00:03" with an id file.
    QString hid = d.attr(QStringLiteral("hid"));
    if (hid.isEmpty())
        hid = d.attr(QStringLiteral("id"));
    if (hid.isEmpty() && d.kernelName.contains(QLatin1Char(':'))
        && !d.kernelName.startsWith(QLatin1String("device:")))
        hid = d.kernelName.section(QLatin1Char(':'), 0, 0);

    // PNP devices list their ids one per line in "id".
    const QString firstId = hid.split(QRegularExpression(QStringLiteral("[\\s|]")),
                                      Qt::SkipEmptyParts)
                                .value(0);
    d.hardwareId = firstId.isEmpty() ? hid : firstId;

    const QString path = d.attr(QStringLiteral("path"));
    if (!path.isEmpty())
        d.locationText = QStringLiteral("ACPI namespace %1").arg(path);

    const QString described = describePnpId(d.hardwareId);
    d.vendorName = HwIds::instance().pnpVendor(d.hardwareId);

    // Objects with no _HID are plain namespace entries (PCI slots, power
    // resources, and so on). Their ACPI path is the only meaningful name, and it
    // is far more informative than the kernel's "device:6b" placeholder.
    if (d.hardwareId.isEmpty()) {
        d.classDescription = QStringLiteral("ACPI namespace object");
        // The full path is what distinguishes these; leaf names repeat across
        // parents (\_SB_.PCI0.S00_ vs \_SB_.PCI0.S28_.S00_).
        d.displayName = path.isEmpty()
                            ? QStringLiteral("ACPI object (%1)").arg(d.kernelName)
                            : QStringLiteral("ACPI %1").arg(path);

        // _ADR/_SUN identify which physical slot the object describes.
        const QString adr = d.attr(QStringLiteral("adr"));
        const QString sun = d.attr(QStringLiteral("sun"));
        if (!adr.isEmpty())
            d.classDescription += QStringLiteral(", address %1").arg(adr);
        if (!sun.isEmpty())
            d.classDescription += QStringLiteral(", slot %1").arg(sun);
        return;
    }

    d.classDescription = described.isEmpty() ? QStringLiteral("ACPI/PNP device") : described;

    QString name = d.attr(QStringLiteral("name"));
    if (name.isEmpty())
        name = described;
    if (name.isEmpty())
        name = d.hardwareId;
    d.displayName = QStringLiteral("%1 (%2)").arg(name, d.kernelName);
}

void describePlatform(DeviceInfo &d)
{
    // Prefer the device-tree compatible string or the ACPI companion's id.
    const QString compatible = Sysfs::read(d.sysPath + QStringLiteral("/of_node/compatible"));
    const QString fwLink = Sysfs::linkName(d.sysPath + QStringLiteral("/firmware_node"));

    d.displayName = d.kernelName;
    d.classDescription = QStringLiteral("Platform device");

    if (!compatible.isEmpty()) {
        d.hardwareId = compatible;
        d.classDescription = QStringLiteral("Platform device (%1)").arg(compatible);
    } else if (!fwLink.isEmpty()) {
        const QString hid = fwLink.section(QLatin1Char(':'), 0, 0);
        const QString described = describePnpId(hid);
        if (!described.isEmpty()) {
            d.displayName = QStringLiteral("%1 (%2)").arg(described, d.kernelName);
            d.classDescription = described;
        }
        d.hardwareId = hid;
    }

    if (d.hardwareId.isEmpty())
        d.hardwareId = d.modalias;
}

void describeInput(DeviceInfo &d)
{
    const QString name = d.attr(QStringLiteral("name"));
    d.displayName = name.isEmpty() ? d.kernelName : name;
    d.classDescription = QStringLiteral("Input device");
    d.vendorName = HwIds::instance().usbVendor(
        static_cast<quint16>(Sysfs::readNumber(d.sysPath, QStringLiteral("id/vendor"))));
    d.hardwareId = QStringLiteral("INPUT\\BUS_%1&VID_%2&PID_%3&VER_%4")
                       .arg(d.attr(QStringLiteral("id/bustype")))
                       .arg(d.attr(QStringLiteral("id/vendor")))
                       .arg(d.attr(QStringLiteral("id/product")))
                       .arg(d.attr(QStringLiteral("id/version")))
                       .toUpper();
    if (const QString phys = d.attr(QStringLiteral("phys")); !phys.isEmpty())
        d.locationText = QStringLiteral("Physical path %1").arg(phys);
}

void describeNet(DeviceInfo &d)
{
    d.displayName = QStringLiteral("Network interface %1").arg(d.kernelName);
    d.classDescription = QStringLiteral("Network interface");
    const QString mac = d.attr(QStringLiteral("address"));
    if (!mac.isEmpty())
        d.serial = mac;

    QStringList bits;
    if (const QString state = d.attr(QStringLiteral("operstate")); !state.isEmpty())
        bits << state;
    if (const QString speed = d.attr(QStringLiteral("speed"));
        !speed.isEmpty() && speed != QStringLiteral("-1"))
        bits << QStringLiteral("%1 Mbit/s").arg(speed);
    if (!bits.isEmpty())
        d.classDescription += QStringLiteral(" (%1)").arg(bits.join(QStringLiteral(", ")));

    d.hardwareId = QStringLiteral("NET\\%1").arg(d.kernelName);
}

void describeBlock(DeviceInfo &d)
{
    const bool isPartition = !d.attr(QStringLiteral("partition")).isEmpty();
    const QString model = Sysfs::read(d.sysPath + QStringLiteral("/device/model"));
    const QString vendor = Sysfs::read(d.sysPath + QStringLiteral("/device/vendor"));
    const qulonglong sectors = Sysfs::readNumber(d.sysPath, QStringLiteral("size"));

    QString label = model.trimmed();
    if (label.isEmpty())
        label = Sysfs::read(d.sysPath + QStringLiteral("/device/name")); // mmcblk
    if (label.isEmpty())
        label = d.kernelName;
    if (!vendor.trimmed().isEmpty()
        && !label.startsWith(vendor.trimmed(), Qt::CaseInsensitive))
        label = QStringLiteral("%1 %2").arg(vendor.trimmed(), label);

    const QString size = sectors ? Sysfs::formatSectors(sectors) : QString();
    d.displayName = size.isEmpty()
                        ? QStringLiteral("%1 (%2)").arg(label, d.kernelName)
                        : QStringLiteral("%1 (%2, %3)").arg(label, d.kernelName, size);

    d.vendorName = vendor.trimmed();
    d.modelName = model.trimmed();
    d.serial = Sysfs::read(d.sysPath + QStringLiteral("/device/serial"));
    d.classDescription = isPartition ? QStringLiteral("Disk partition")
                                     : QStringLiteral("Block device");
    if (!isPartition) {
        const bool rotational =
            Sysfs::read(d.sysPath, QStringLiteral("queue/rotational")) == QLatin1String("1");
        const bool removable = Sysfs::read(d.sysPath, QStringLiteral("removable")) == QLatin1String("1");
        QStringList tags;
        tags << (rotational ? QStringLiteral("rotational") : QStringLiteral("non-rotational"));
        if (removable)
            tags << QStringLiteral("removable");
        d.classDescription += QStringLiteral(" (%1)").arg(tags.join(QStringLiteral(", ")));
    }
    d.hardwareId = QStringLiteral("BLOCK\\%1").arg(d.kernelName);
}

void describeDrm(DeviceInfo &d)
{
    // card0 is the adapter; card0-HDMI-A-1 etc. are connectors.
    const bool isConnector = d.kernelName.contains(QLatin1Char('-'));
    if (!isConnector) {
        d.displayName = QStringLiteral("DRM device %1").arg(d.kernelName);
        d.classDescription = QStringLiteral("Direct Rendering Manager device");
        return;
    }

    const QString connector = d.kernelName.section(QLatin1Char('-'), 1);
    const QString status = d.attr(QStringLiteral("status"));
    const QByteArray blob = Sysfs::readRaw(d.sysPath + QStringLiteral("/edid"), 32768);

    if (!blob.isEmpty()) {
        auto info = std::make_shared<EdidInfo>(parseEdid(blob));
        if (info->valid) {
            d.edid = info;
            d.displayName = QStringLiteral("%1 on %2").arg(info->displayName(), connector);
            d.vendorName = info->manufacturerName.isEmpty() ? info->manufacturerId
                                                            : info->manufacturerName;
            d.modelName = info->monitorName;
            d.serial = info->serialText.isEmpty()
                           ? (info->serialNumber ? QString::number(info->serialNumber) : QString())
                           : info->serialText;
        }
    }
    if (d.displayName.isEmpty()) {
        d.displayName = status == QLatin1String("connected")
                            ? QStringLiteral("Display on %1").arg(connector)
                            : QStringLiteral("%1 (%2)").arg(connector, status.isEmpty()
                                                                          ? QStringLiteral("unknown")
                                                                          : status);
    }
    d.classDescription = QStringLiteral("Display output (%1)")
                             .arg(status.isEmpty() ? QStringLiteral("unknown") : status);
    d.locationText = QStringLiteral("DRM connector %1").arg(connector);
    d.hardwareId = QStringLiteral("DISPLAY\\%1").arg(d.kernelName);
}

void describeI2c(DeviceInfo &d)
{
    const QString name = d.attr(QStringLiteral("name"));
    if (d.kernelName.startsWith(QLatin1String("i2c-"))
        && !d.kernelName.contains(QLatin1Char('.'))) {
        d.displayName = name.isEmpty() ? d.kernelName
                                       : QStringLiteral("%1 (%2)").arg(name, d.kernelName);
        d.classDescription = QStringLiteral("I2C/SMBus adapter");
    } else {
        d.displayName = name.isEmpty() ? d.kernelName
                                       : QStringLiteral("%1 (%2)").arg(name, d.kernelName);
        d.classDescription = QStringLiteral("I2C client");
        // Client names encode the address: "0-0050" -> bus 0, address 0x50.
        const QStringList parts = d.kernelName.split(QLatin1Char('-'));
        if (parts.size() == 2) {
            bool ok = false;
            const uint addr = parts.at(1).toUInt(&ok, 16);
            if (ok)
                d.locationText = QStringLiteral("I2C bus %1, address 0x%2")
                                     .arg(parts.at(0))
                                     .arg(addr, 2, 16, QLatin1Char('0'));
        }
    }
    d.hardwareId = QStringLiteral("I2C\\%1").arg(name.isEmpty() ? d.kernelName : name);
}

void describeVirtio(DeviceInfo &d)
{
    // The virtio device id says what it actually is.
    static const QHash<uint, QString> kinds = {
        {1, QStringLiteral("network card")},   {2, QStringLiteral("block device")},
        {3, QStringLiteral("console")},        {4, QStringLiteral("entropy source")},
        {5, QStringLiteral("memory balloon")}, {8, QStringLiteral("SCSI host")},
        {9, QStringLiteral("9P transport")},   {16, QStringLiteral("GPU")},
        {18, QStringLiteral("input device")},  {19, QStringLiteral("vsock transport")},
        {21, QStringLiteral("IOMMU")},         {22, QStringLiteral("memory device")},
        {23, QStringLiteral("audio device")},  {25, QStringLiteral("pmem device")},
    };
    const uint id = static_cast<uint>(Sysfs::readNumber(d.sysPath, QStringLiteral("device")));
    const QString kind = kinds.value(id);
    d.classDescription = kind.isEmpty() ? QStringLiteral("Virtio device")
                                        : QStringLiteral("Virtio %1").arg(kind);
    d.displayName = QStringLiteral("%1 (%2)").arg(d.classDescription, d.kernelName);
    d.vendorName = QStringLiteral("Red Hat / Virtio");
    d.hardwareId = QStringLiteral("VIRTIO\\%1").arg(id);
}

void describeSimple(DeviceInfo &d, const QString &classText, const QString &nameAttr = {})
{
    const QString name = nameAttr.isEmpty() ? QString() : d.attr(nameAttr);
    d.classDescription = classText;
    d.displayName = name.isEmpty() ? QStringLiteral("%1 (%2)").arg(classText, d.kernelName)
                                   : QStringLiteral("%1 (%2)").arg(name, d.kernelName);
}

} // namespace

// ---------------------------------------------------------------------- public

QString describePnpId(const QString &id)
{
    if (id.isEmpty())
        return {};
    const QString upper = id.toUpper();
    if (const QString known = pnpDescriptions().value(upper); !known.isEmpty())
        return known;
    // Fall back to the vendor prefix, e.g. "LEN0068" -> "Lenovo".
    const QString vendor = HwIds::instance().pnpVendor(upper);
    if (!vendor.isEmpty())
        return QStringLiteral("%1 device (%2)").arg(vendor, upper);
    return {};
}

bool testCapabilityBit(const QString &mask, int bit)
{
    // sysfs prints the bitmask as space-separated 64-bit hex words, most
    // significant word first.
    const QStringList words = mask.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty())
        return false;
    const int wordIndex = bit / 64;
    const int bitIndex = bit % 64;
    const int fromEnd = words.size() - 1 - wordIndex;
    if (fromEnd < 0)
        return false;
    bool ok = false;
    const qulonglong word = words.at(fromEnd).toULongLong(&ok, 16);
    return ok && ((word >> bitIndex) & 1ull);
}

BusType identifyBus(const DeviceInfo &d)
{
    if (d.sysPath == QStringLiteral("/sys/devices/virtual"))
        return BusType::Virtual;

    BusType bus = busFromSubsystem(d.subsystem);

    // A USB node is either a device (has idVendor) or an interface.
    if (bus == BusType::Usb && Sysfs::exists(d.sysPath + QStringLiteral("/bInterfaceClass")))
        bus = BusType::UsbInterface;

    if (bus == BusType::Unknown) {
        if (d.sysPath.startsWith(QStringLiteral("/sys/devices/virtual/")))
            bus = BusType::Virtual;
        else if (d.kernelName.startsWith(QLatin1String("nvme")))
            bus = BusType::Nvme;
    }
    return bus;
}

void describe(DeviceInfo &d)
{
    switch (d.bus) {
    case BusType::Pci:          describePci(d); break;
    case BusType::Usb:          describeUsbDevice(d); break;
    case BusType::UsbInterface: describeUsbInterface(d); break;
    case BusType::Acpi:
    case BusType::Pnp:          describeAcpiOrPnp(d); break;
    case BusType::Platform:     describePlatform(d); break;
    case BusType::Input:        describeInput(d); break;
    case BusType::Net:          describeNet(d); break;
    case BusType::Block:        describeBlock(d); break;
    case BusType::Drm:          describeDrm(d); break;
    case BusType::I2c:          describeI2c(d); break;
    case BusType::Virtio:       describeVirtio(d); break;

    case BusType::Hid:
        describeSimple(d, QStringLiteral("HID device"));
        d.hardwareId = d.modalias;
        break;
    case BusType::Sound:
        describeSimple(d, QStringLiteral("Sound device"), QStringLiteral("id"));
        break;
    case BusType::Cpu:
        describeSimple(d, QStringLiteral("Logical processor"));
        break;
    case BusType::Hwmon:
        describeSimple(d, QStringLiteral("Hardware monitor"), QStringLiteral("name"));
        break;
    case BusType::Thermal:
        describeSimple(d, QStringLiteral("Thermal zone"), QStringLiteral("type"));
        break;
    case BusType::Led:
        describeSimple(d, QStringLiteral("LED"));
        break;
    case BusType::Backlight:
        describeSimple(d, QStringLiteral("Backlight control"));
        break;
    case BusType::PowerSupply:
        describeSimple(d, QStringLiteral("Power supply"), QStringLiteral("type"));
        break;
    case BusType::Tty:
        describeSimple(d, QStringLiteral("Serial / TTY port"));
        break;
    case BusType::Scsi:
        describeSimple(d, QStringLiteral("SCSI object"), QStringLiteral("model"));
        break;
    case BusType::Nvme:
        describeSimple(d, QStringLiteral("NVMe controller"), QStringLiteral("model"));
        break;
    case BusType::Serio:
        describeSimple(d, QStringLiteral("Serio (PS/2) port"), QStringLiteral("description"));
        break;
    case BusType::Memory:
        describeSimple(d, QStringLiteral("Memory block"));
        break;
    case BusType::Iommu:
        describeSimple(d, QStringLiteral("IOMMU unit"));
        break;
    case BusType::Machine:
        describeSimple(d, QStringLiteral("DMI/SMBIOS table"));
        break;
    default:
        break;
    }

    if (d.displayName.isEmpty()) {
        // Generic fallback: the subsystem plus the kernel name is still useful.
        d.displayName = d.subsystem.isEmpty()
                            ? d.kernelName
                            : QStringLiteral("%1 (%2)").arg(d.kernelName, d.subsystem);
    }
    if (d.classDescription.isEmpty() && !d.subsystem.isEmpty())
        d.classDescription = QStringLiteral("%1 device").arg(d.subsystem);
    if (d.hardwareId.isEmpty())
        d.hardwareId = d.modalias;
}

// -------------------------------------------------------------- categorisation

namespace {

Category categorisePci(const DeviceInfo &d, const QSet<QString> &subs, const QSet<QString> &tags)
{
    const quint8 base = static_cast<quint8>((d.pciClassCode >> 16) & 0xff);
    const quint8 sub = static_cast<quint8>((d.pciClassCode >> 8) & 0xff);

    switch (base) {
    case 0x01: return Category::StorageControllers;
    case 0x02:
        if (tags.contains(QStringLiteral("wireless")))
            return Category::Wireless;
        return Category::NetworkAdapters;
    case 0x03: return Category::DisplayAdapters;
    case 0x04:
        if (sub == 0x01 || sub == 0x03)
            return Category::AudioDevices;
        return Category::MultimediaControllers;
    case 0x05: return Category::Memory;
    case 0x06: return Category::PciBridges;
    case 0x07:
        if (sub == 0x03)
            return Category::Modems;
        if (sub == 0x01)
            return Category::ParallelPorts;
        return Category::SerialPorts;
    case 0x08:
        if (sub == 0x06)
            return Category::Iommu;
        return Category::SystemDevices;
    case 0x09: return Category::HumanInterfaceDevices;
    case 0x0b: return Category::Processors;
    case 0x0c:
        if (sub == 0x03)
            return Category::UsbControllers;
        if (sub == 0x05)
            return Category::I2cBuses;
        return Category::SystemDevices;
    case 0x0d:
        if (sub == 0x11)
            return Category::Bluetooth;
        return Category::Wireless;
    case 0x10: return Category::SecurityDevices;
    case 0x11: return Category::Sensors;
    default:
        break;
    }

    // Unclassified or vendor-specific: let the children speak. QEMU exposes most
    // virtio functions with PCI class 0x00, so this is the common path in VMs.
    if (subs.contains(QStringLiteral("virtio")))
        return Category::VirtioDevices;
    if (subs.contains(QStringLiteral("net")))
        return Category::NetworkAdapters;
    if (subs.contains(QStringLiteral("drm")))
        return Category::DisplayAdapters;
    if (subs.contains(QStringLiteral("sound")))
        return Category::AudioDevices;
    if (subs.contains(QStringLiteral("block")))
        return Category::StorageControllers;
    if (subs.contains(QStringLiteral("input")))
        return Category::HumanInterfaceDevices;
    return Category::Unknown;
}

Category categoriseUsb(const DeviceInfo &d, const QSet<QString> &subs, const QSet<QString> &tags)
{
    if (d.usbDeviceClass == 0x09)
        return Category::UsbHubs;

    // Interface classes gathered from the children are the reliable signal for
    // composite devices (bDeviceClass == 0).
    if (tags.contains(QStringLiteral("if-video")))
        return Category::Cameras;
    if (tags.contains(QStringLiteral("if-printer")))
        return Category::Printers;
    if (tags.contains(QStringLiteral("if-audio")))
        return Category::AudioDevices;
    if (tags.contains(QStringLiteral("if-bluetooth")))
        return Category::Bluetooth;
    if (tags.contains(QStringLiteral("if-keyboard")))
        return Category::Keyboards;
    if (tags.contains(QStringLiteral("if-mouse")))
        return Category::MiceAndPointing;
    if (tags.contains(QStringLiteral("if-hid")))
        return Category::HumanInterfaceDevices;
    if (tags.contains(QStringLiteral("if-storage")))
        return Category::DiskDrives;
    if (tags.contains(QStringLiteral("if-network")))
        return Category::NetworkAdapters;
    if (subs.contains(QStringLiteral("net")))
        return Category::NetworkAdapters;

    switch (d.usbDeviceClass) {
    case 0x01: return Category::AudioDevices;
    case 0x02: return Category::NetworkAdapters;
    case 0x03: return Category::HumanInterfaceDevices;
    case 0x07: return Category::Printers;
    case 0x08: return Category::DiskDrives;
    case 0x0e: return Category::Cameras;
    case 0xe0: return Category::Bluetooth;
    default:   break;
    }
    return Category::UsbDevices;
}

Category categoriseInput(const DeviceInfo &d)
{
    const QString ev = d.attr(QStringLiteral("capabilities/ev"));
    const QString key = d.attr(QStringLiteral("capabilities/key"));
    const QString rel = d.attr(QStringLiteral("capabilities/rel"));
    const QString abs = d.attr(QStringLiteral("capabilities/abs"));
    const QString name = d.attr(QStringLiteral("name"));

    constexpr int EV_KEY = 0x01, EV_REL = 0x02, EV_ABS = 0x03;
    constexpr int KEY_A = 30, KEY_Z = 44;
    constexpr int BTN_LEFT = 0x110, BTN_TOOL_FINGER = 0x145;
    constexpr int REL_X = 0x00, REL_Y = 0x01;
    constexpr int ABS_MT_POSITION_X = 0x35;

    const bool hasKeys = testCapabilityBit(ev, EV_KEY);
    const bool hasRel = testCapabilityBit(ev, EV_REL);
    const bool hasAbs = testCapabilityBit(ev, EV_ABS);

    const bool looksKeyboard = hasKeys && testCapabilityBit(key, KEY_A)
                               && testCapabilityBit(key, KEY_Z);
    const bool looksMouse = hasRel && testCapabilityBit(rel, REL_X)
                            && testCapabilityBit(rel, REL_Y)
                            && testCapabilityBit(key, BTN_LEFT);
    const bool looksTouch = hasAbs && (testCapabilityBit(abs, ABS_MT_POSITION_X)
                                       || testCapabilityBit(key, BTN_TOOL_FINGER));

    if (looksTouch || name.contains(QStringLiteral("Touchpad"), Qt::CaseInsensitive)
        || name.contains(QStringLiteral("Trackpad"), Qt::CaseInsensitive))
        return Category::MiceAndPointing;
    if (looksMouse || name.contains(QStringLiteral("Mouse"), Qt::CaseInsensitive))
        return Category::MiceAndPointing;
    if (looksKeyboard || name.contains(QStringLiteral("Keyboard"), Qt::CaseInsensitive))
        return Category::Keyboards;
    return Category::HumanInterfaceDevices;
}

// Many kernel class subsystems have no dedicated BusType because nothing special
// needs decoding for them, but they should still land in a sensible folder rather
// than "Other devices".
Category categoriseBySubsystem(const QString &subsystem)
{
    static const QHash<QString, Category> map = {
        // storage plumbing
        {QStringLiteral("ata_port"), Category::StorageControllers},
        {QStringLiteral("ata_link"), Category::StorageControllers},
        {QStringLiteral("ata_device"), Category::StorageControllers},
        {QStringLiteral("scsi_host"), Category::StorageControllers},
        {QStringLiteral("scsi_device"), Category::StorageControllers},
        {QStringLiteral("scsi_disk"), Category::StorageControllers},
        {QStringLiteral("scsi_generic"), Category::StorageControllers},
        {QStringLiteral("nvme-generic"), Category::StorageControllers},
        {QStringLiteral("bsg"), Category::StorageControllers},
        // input
        {QStringLiteral("hidraw"), Category::HumanInterfaceDevices},
        // radios
        {QStringLiteral("ieee80211"), Category::Wireless},
        {QStringLiteral("rfkill"), Category::Wireless},
        {QStringLiteral("bluetooth"), Category::Bluetooth},
        {QStringLiteral("wwan"), Category::Modems},
        // media
        {QStringLiteral("video4linux"), Category::Cameras},
        {QStringLiteral("media"), Category::Cameras},
        {QStringLiteral("drm_dp_aux_dev"), Category::Monitors},
        // sensors
        {QStringLiteral("iio"), Category::Sensors},
        // printing
        {QStringLiteral("printer"), Category::Printers},
        {QStringLiteral("ppdev"), Category::ParallelPorts},
        {QStringLiteral("parport"), Category::ParallelPorts},
        // security
        {QStringLiteral("tpm"), Category::SecurityDevices},
        {QStringLiteral("tpmrm"), Category::SecurityDevices},
        // core plumbing
        {QStringLiteral("regulator"), Category::SystemDevices},
        {QStringLiteral("faux"), Category::SystemDevices},
        {QStringLiteral("rtc"), Category::SystemDevices},
        {QStringLiteral("pps"), Category::SystemDevices},
        {QStringLiteral("ptp"), Category::SystemDevices},
        {QStringLiteral("watchdog"), Category::SystemDevices},
        {QStringLiteral("misc"), Category::SystemDevices},
        {QStringLiteral("mem"), Category::SystemDevices},
        {QStringLiteral("dax"), Category::SystemDevices},
        {QStringLiteral("nvmem"), Category::SystemDevices},
        {QStringLiteral("dma"), Category::SystemDevices},
        {QStringLiteral("dma_heap"), Category::SystemDevices},
        {QStringLiteral("devfreq"), Category::SystemDevices},
        {QStringLiteral("powercap"), Category::SystemDevices},
        {QStringLiteral("extcon"), Category::SystemDevices},
        {QStringLiteral("edac"), Category::Memory},
        {QStringLiteral("node"), Category::Memory},
        {QStringLiteral("graphics"), Category::DisplayAdapters},
        {QStringLiteral("accel"), Category::MultimediaControllers},
        {QStringLiteral("vtconsole"), Category::SystemDevices},
        {QStringLiteral("container"), Category::SystemDevices},
        {QStringLiteral("devlink"), Category::SystemDevices},
    };
    return map.value(subsystem, Category::Unknown);
}

Category categoriseBlock(const DeviceInfo &d)
{
    if (!d.attr(QStringLiteral("partition")).isEmpty())
        return Category::StorageVolumes;
    if (d.kernelName.startsWith(QLatin1String("sr")) || d.kernelName.startsWith(QLatin1String("scd")))
        return Category::CdromDrives;
    if (d.kernelName.startsWith(QLatin1String("dm-")) || d.kernelName.startsWith(QLatin1String("md")))
        return Category::StorageVolumes;
    if (d.kernelName.startsWith(QLatin1String("loop"))
        || d.kernelName.startsWith(QLatin1String("ram"))
        || d.kernelName.startsWith(QLatin1String("zram")))
        return Category::SoftwareDevices;
    return Category::DiskDrives;
}

} // namespace

Category categorise(const DeviceInfo &d, const QSet<QString> &subs, const QSet<QString> &tags)
{
    switch (d.bus) {
    case BusType::Pci:
        return categorisePci(d, subs, tags);
    case BusType::Usb:
        return categoriseUsb(d, subs, tags);
    case BusType::UsbInterface:
        return Category::UsbDevices;
    case BusType::Input:
        return categoriseInput(d);
    case BusType::Block:
        return categoriseBlock(d);
    case BusType::Net:
        if (tags.contains(QStringLiteral("wireless"))
            || Sysfs::exists(d.sysPath + QStringLiteral("/phy80211")))
            return Category::Wireless;
        return Category::NetworkAdapters;
    case BusType::Drm:
        return d.kernelName.contains(QLatin1Char('-')) ? Category::Monitors
                                                       : Category::DisplayAdapters;
    case BusType::Sound:
        return Category::AudioDevices;
    case BusType::Hid:
        return Category::HumanInterfaceDevices;
    case BusType::Cpu:
        return Category::Processors;
    case BusType::Memory:
        return Category::Memory;
    case BusType::Hwmon:
        return Category::Sensors;
    case BusType::Thermal:
        return Category::Thermal;
    case BusType::Led:
    case BusType::Backlight:
        return Category::Leds;
    case BusType::PowerSupply:
        return Category::Batteries;
    case BusType::Tty:
        return Category::SerialPorts;
    case BusType::Scsi:
    case BusType::Nvme:
    case BusType::Mmc:
        return Category::StorageControllers;
    case BusType::I2c:
        return Category::I2cBuses;
    case BusType::Spi:
        return Category::SpiBuses;
    case BusType::Gpio:
        return Category::Gpio;
    case BusType::Iommu:
        return Category::Iommu;
    case BusType::Virtio:
        // Keep virtio devices together; their function is in the description.
        return Category::VirtioDevices;
    case BusType::Serio:
        return Category::HumanInterfaceDevices;
    case BusType::Mdio:
        return Category::NetworkAdapters;
    case BusType::Machine:
        return Category::Firmware;
    case BusType::Acpi:
    case BusType::Pnp: {
        const QString hid = d.hardwareId.toUpper();
        if (hid.startsWith(QLatin1String("PNP03")) )
            return Category::Keyboards;
        if (hid == QLatin1String("PNP0F13") || hid == QLatin1String("PNP0F03"))
            return Category::MiceAndPointing;
        if (hid == QLatin1String("PNP0400") || hid == QLatin1String("PNP0401"))
            return Category::ParallelPorts;
        if (hid == QLatin1String("PNP0501") || hid == QLatin1String("PNP0500"))
            return Category::SerialPorts;
        if (hid == QLatin1String("LNXTHERM"))
            return Category::Thermal;
        if (hid == QLatin1String("PNP0C0A") || hid == QLatin1String("ACPI0003"))
            return Category::Batteries;
        if (hid == QLatin1String("LNXCPU") || hid == QLatin1String("ACPI0007"))
            return Category::Processors;
        if (hid == QLatin1String("LNXVIDEO"))
            return Category::DisplayAdapters;
        return Category::AcpiDevices;
    }
    case BusType::Platform: {
        if (subs.contains(QStringLiteral("input")))
            return Category::HumanInterfaceDevices;
        if (subs.contains(QStringLiteral("net")))
            return Category::NetworkAdapters;
        if (subs.contains(QStringLiteral("sound")))
            return Category::AudioDevices;
        if (subs.contains(QStringLiteral("drm")))
            return Category::DisplayAdapters;
        return Category::PlatformDevices;
    }
    case BusType::Virtual:
        return Category::SoftwareDevices;
    case BusType::Unknown:
        break;
    }

    if (const Category byClass = categoriseBySubsystem(d.subsystem);
        byClass != Category::Unknown)
        return byClass;

    // Bus container directories such as /sys/devices/pci0000:00 have no
    // subsystem of their own but clearly belong with the bridges.
    if (d.subsystem.isEmpty() && d.kernelName.startsWith(QLatin1String("pci")))
        return Category::PciBridges;

    if (d.isVirtual())
        return Category::SoftwareDevices;
    return Category::Unknown;
}

// -------------------------------------------------------------------- plumbing

bool isPlumbing(const DeviceInfo &d)
{
    // Per-CPU kernel interfaces and bookkeeping objects. Present but not
    // interesting unless the user asks for hidden devices.
    static const QSet<QString> noisySubsystems = {
        QStringLiteral("workqueue"),  QStringLiteral("bdi"),
        QStringLiteral("msr"),        QStringLiteral("cpuid"),
        QStringLiteral("machinecheck"), QStringLiteral("event_source"),
        QStringLiteral("clockevents"), QStringLiteral("clocksource"),
        QStringLiteral("vc"),          QStringLiteral("vtconsole"),
        QStringLiteral("mem"),         QStringLiteral("bsg"),
        QStringLiteral("memory_tiering"), QStringLiteral("devlink"),
        QStringLiteral("wakeup"),      QStringLiteral("edac"),
        QStringLiteral("node"),        QStringLiteral("container"),
        QStringLiteral("dma_heap"),    QStringLiteral("nvmem"),
        QStringLiteral("scsi_generic"), QStringLiteral("scsi_disk"),
        QStringLiteral("scsi_device"),  QStringLiteral("pci_bus"),
        // The serial-base layer sits between the 8250 platform device and the
        // tty; the ttyS* node is the object users care about.
        QStringLiteral("serial-base"),
        QStringLiteral("bsg"),          QStringLiteral("hidraw"),
    };
    if (noisySubsystems.contains(d.subsystem))
        return true;

    // /dev node objects hanging off an input device (event0, mouse0, js0, ts0)
    // duplicate their parent rather than adding a device.
    if (d.subsystem == QLatin1String("input")) {
        static const QRegularExpression nodeObject(
            QStringLiteral("^(event|mouse|js|ts)\\d+$"));
        if (nodeObject.match(d.kernelName).hasMatch())
            return true;
    }

    // Container directories under /sys/devices/system (cpu, memory, node) hold
    // the real objects but are not devices themselves.
    if (d.subsystem.isEmpty() && d.sysPath.startsWith(QStringLiteral("/sys/devices/system/")))
        return true;

    // USB endpoints and port pseudo-devices belong in the details, not the tree.
    if (d.kernelName.startsWith(QLatin1String("ep_")))
        return true;
    if (d.kernelName.contains(QLatin1String("-port")) && d.subsystem.isEmpty())
        return true;
    if (d.kernelName.startsWith(QLatin1String("wakeup")))
        return true;

    // 128 memory blocks add nothing; the aggregate is shown on the Computer node.
    if (d.subsystem == QLatin1String("memory"))
        return true;

    // Virtual TTYs; keep real serial ports (ttyS*, ttyUSB*, ttyACM*).
    if (d.subsystem == QLatin1String("tty")) {
        static const QRegularExpression real(
            QStringLiteral("^tty(S|USB|ACM|AMA|mxc|O|GS)\\d+$"));
        if (!real.match(d.kernelName).hasMatch())
            return true;
        // The 8250 driver registers a fixed array of ports (typically 32) whether
        // or not the hardware exists. Unpopulated ones report a zero I/O address
        // and zero UART clock; listing all 32 would drown the real ports.
        if (d.kernelName.startsWith(QLatin1String("ttyS"))) {
            const QString port = d.attr(QStringLiteral("port"));
            const QString clock = d.attr(QStringLiteral("uartclk"));
            const bool noAddress = port.isEmpty() || port == QLatin1String("0x0")
                                   || port == QLatin1String("0");
            const bool noClock = clock == QLatin1String("0");
            if (noAddress && noClock)
                return true;
        }
    }

    // Devices with no subsystem and no attributes are pure directory scaffolding.
    if (d.subsystem.isEmpty() && d.attrs.size() <= 1)
        return true;

    if (d.sysPath.startsWith(QStringLiteral("/sys/devices/virtual/")))
        return true;

    return false;
}

namespace {

// Buses where a missing driver really does mean "this hardware is not working",
// i.e. the Windows yellow-"!" case. Everything else either inherits a driver
// from its parent or is a firmware/bookkeeping object that never has one.
bool driverIsExpected(const DeviceInfo &d)
{
    switch (d.bus) {
    case BusType::Usb:
    case BusType::UsbInterface:
    case BusType::Virtio:
    case BusType::Spi:
    case BusType::Hid:
    case BusType::Mmc:
    case BusType::Serio:
    case BusType::Nvme:
        return true;

    case BusType::Pci:
        // Host bridges, ISA bridges and PCI-to-PCI bridges are enumerated and
        // used by the PCI core itself; only PCIe ports ever bind pcieport, so a
        // driverless bridge is normal rather than a fault.
        return ((d.pciClassCode >> 16) & 0xff) != 0x06;

    case BusType::I2c:
        // Adapters are created by their parent's driver; only clients bind.
        return !d.kernelName.startsWith(QLatin1String("i2c-"));

    case BusType::Scsi:
        // Only nodes on the "scsi" bus proper bind sd/sr/st. The scsi_device,
        // scsi_disk and scsi_generic directories are class views of the same
        // hardware and never have a driver of their own, and host*/target* are
        // containers.
        return d.subsystem == QLatin1String("scsi")
               && !d.kernelName.startsWith(QLatin1String("target"))
               && !d.kernelName.startsWith(QLatin1String("host"));

    default:
        return false;
    }
}

} // namespace

void determineStatus(DeviceInfo &d)
{
    if (d.hasDriver) {
        d.status = DeviceStatus::Working;
        d.statusText = QStringLiteral("This device is working properly. Driver \"%1\" is bound.")
                           .arg(d.driver);
        return;
    }

    if (driverIsExpected(d)) {
        // Real hardware on a real bus with nothing bound.
        d.status = DeviceStatus::NoDriver;
        d.statusText = QStringLiteral(
            "No kernel driver is bound to this device. It will not function until a "
            "matching module is loaded.\n\nModalias: %1")
                           .arg(d.modalias.isEmpty() ? QStringLiteral("(none)") : d.modalias);
        return;
    }

    d.status = DeviceStatus::Informational;

    // Explain why no driver is expected, rather than leaving it looking broken.
    switch (d.bus) {
    case BusType::Acpi:
    case BusType::Pnp:
        d.statusText = QStringLiteral(
            "This is an object in the firmware's ACPI namespace. The kernel binds drivers "
            "to only a handful of these; the rest simply describe the platform, so having "
            "no driver is normal and not a fault.");
        break;
    case BusType::Platform:
        d.statusText = QStringLiteral(
            "Platform device. Many are created from firmware descriptions purely so that "
            "resources are reserved, and never have a driver bound.");
        break;
    case BusType::Net:
    case BusType::Block:
    case BusType::Input:
    case BusType::Sound:
    case BusType::Drm:
    case BusType::Hwmon:
    case BusType::Thermal:
    case BusType::Led:
    case BusType::Backlight:
    case BusType::PowerSupply:
    case BusType::Tty:
    case BusType::Cpu:
        d.statusText = QStringLiteral(
            "Kernel class device. It is created and driven by its parent's driver, so it "
            "has no driver binding of its own.");
        break;
    case BusType::I2c:
        d.statusText = QStringLiteral(
            "I2C/SMBus adapter, created by the controller's driver. Adapters do not bind "
            "drivers themselves; their clients do.");
        break;
    case BusType::Scsi:
        d.statusText = QStringLiteral(
            "SCSI host or target container. Only the logical-unit nodes below it bind a "
            "driver such as sd or sr.");
        break;
    default:
        d.statusText.clear();
        break;
    }
}

} // namespace Classifier
