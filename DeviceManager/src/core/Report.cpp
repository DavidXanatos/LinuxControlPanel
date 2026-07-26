#include "core/Report.h"

#include "core/Classifier.h"
#include "core/HwIds.h"
#include "core/SysfsUtil.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

namespace DeviceDetail {
namespace {

QString yesNo(const QString &raw)
{
    if (raw == QLatin1String("1"))
        return QStringLiteral("Yes");
    if (raw == QLatin1String("0"))
        return QStringLiteral("No");
    return raw;
}

QString hex16(quint16 v)
{
    return QStringLiteral("0x%1").arg(v, 4, 16, QLatin1Char('0'));
}

// ---------------------------------------------------------------- per-bus detail

void addPciDetails(const DeviceInfo &d, PropertyGroup &g)
{
    const HwIds &ids = HwIds::instance();
    g.add(QStringLiteral("Slot (domain:bus:device.function)"), d.pciSlot);
    g.add(QStringLiteral("Vendor ID"),
          QStringLiteral("%1  %2").arg(hex16(d.pciVendorId), ids.pciVendor(d.pciVendorId)));
    g.add(QStringLiteral("Device ID"),
          QStringLiteral("%1  %2").arg(hex16(d.pciDeviceId),
                                       ids.pciDevice(d.pciVendorId, d.pciDeviceId)));
    if (d.pciSubVendorId || d.pciSubDeviceId) {
        g.add(QStringLiteral("Subsystem vendor"),
              QStringLiteral("%1  %2").arg(hex16(d.pciSubVendorId),
                                           ids.pciVendor(d.pciSubVendorId)));
        g.add(QStringLiteral("Subsystem device"),
              QStringLiteral("%1  %2").arg(hex16(d.pciSubDeviceId), d.subsystemName));
    }
    g.add(QStringLiteral("Class code"),
          QStringLiteral("0x%1  %2")
              .arg(d.pciClassCode, 6, 16, QLatin1Char('0'))
              .arg(d.classDescription));
    g.add(QStringLiteral("Base class"),
          ids.pciBaseClass(static_cast<quint8>((d.pciClassCode >> 16) & 0xff)));
    g.add(QStringLiteral("Sub class"),
          ids.pciSubClass(static_cast<quint8>((d.pciClassCode >> 16) & 0xff),
                          static_cast<quint8>((d.pciClassCode >> 8) & 0xff)));
    g.add(QStringLiteral("Revision"), d.attr(QStringLiteral("revision")));
    g.add(QStringLiteral("Programming interface"),
          QStringLiteral("0x%1").arg(d.pciClassCode & 0xff, 2, 16, QLatin1Char('0')));

    g.add(QStringLiteral("Current link speed"), d.attr(QStringLiteral("current_link_speed")));
    g.add(QStringLiteral("Current link width"), d.attr(QStringLiteral("current_link_width")));
    g.add(QStringLiteral("Maximum link speed"), d.attr(QStringLiteral("max_link_speed")));
    g.add(QStringLiteral("Maximum link width"), d.attr(QStringLiteral("max_link_width")));
    g.add(QStringLiteral("NUMA node"), d.attr(QStringLiteral("numa_node")));
    g.add(QStringLiteral("Local CPU list"), d.attr(QStringLiteral("local_cpulist")));
    g.add(QStringLiteral("DMA mask bits"), d.attr(QStringLiteral("dma_mask_bits")));
    g.add(QStringLiteral("Consistent DMA mask bits"),
          d.attr(QStringLiteral("consistent_dma_mask_bits")));
    g.add(QStringLiteral("Power state"), d.attr(QStringLiteral("power_state")));
    g.add(QStringLiteral("D3cold allowed"), yesNo(d.attr(QStringLiteral("d3cold_allowed"))));
    g.add(QStringLiteral("MSI bus enabled"), yesNo(d.attr(QStringLiteral("msi_bus"))));
    g.add(QStringLiteral("ARI enabled"), yesNo(d.attr(QStringLiteral("ari_enabled"))));
    g.add(QStringLiteral("Boot VGA device"), yesNo(d.attr(QStringLiteral("boot_vga"))));
    g.add(QStringLiteral("SR-IOV total VFs"), d.attr(QStringLiteral("sriov_totalvfs")));
    g.add(QStringLiteral("SR-IOV active VFs"), d.attr(QStringLiteral("sriov_numvfs")));
}

void addUsbDetails(const DeviceInfo &d, PropertyGroup &g)
{
    const HwIds &ids = HwIds::instance();
    g.add(QStringLiteral("Vendor ID"),
          QStringLiteral("%1  %2").arg(hex16(d.usbVendorId), ids.usbVendor(d.usbVendorId)));
    g.add(QStringLiteral("Product ID"),
          QStringLiteral("%1  %2").arg(hex16(d.usbProductId),
                                       ids.usbProduct(d.usbVendorId, d.usbProductId)));
    g.add(QStringLiteral("Manufacturer string"), d.attr(QStringLiteral("manufacturer")));
    g.add(QStringLiteral("Product string"), d.attr(QStringLiteral("product")));
    g.add(QStringLiteral("Serial string"), d.attr(QStringLiteral("serial")));
    g.add(QStringLiteral("USB version"), d.usbVersion);
    g.add(QStringLiteral("Negotiated speed"), d.usbSpeed);
    // Split across rows; a single combined string gets elided in the table.
    const QString clsName = ids.usbClass(d.usbDeviceClass);
    g.add(QStringLiteral("Device class"),
          QStringLiteral("0x%1  %2")
              .arg(d.usbDeviceClass, 2, 16, QLatin1Char('0'))
              .arg(clsName.isEmpty() ? QStringLiteral("(unknown)") : clsName));
    g.add(QStringLiteral("Device subclass"),
          QStringLiteral("0x%1  %2")
              .arg(d.usbDeviceSubClass, 2, 16, QLatin1Char('0'))
              .arg(ids.usbSubClass(d.usbDeviceClass, d.usbDeviceSubClass)));
    g.add(QStringLiteral("Device protocol"),
          QStringLiteral("0x%1  %2")
              .arg(d.usbDeviceProtocol, 2, 16, QLatin1Char('0'))
              .arg(ids.usbProtocol(d.usbDeviceClass, d.usbDeviceSubClass, d.usbDeviceProtocol)));
    if (d.usbNumInterfaces)
        g.add(QStringLiteral("Interfaces"), QString::number(d.usbNumInterfaces));
    g.add(QStringLiteral("Configurations"), d.attr(QStringLiteral("bNumConfigurations")));
    g.add(QStringLiteral("Maximum power"), d.usbMaxPower);
    g.add(QStringLiteral("Maximum packet size"), d.attr(QStringLiteral("bMaxPacketSize0")));
    g.add(QStringLiteral("Bus number"), d.attr(QStringLiteral("busnum")));
    g.add(QStringLiteral("Device number"), d.attr(QStringLiteral("devnum")));
    g.add(QStringLiteral("Port path"), d.attr(QStringLiteral("devpath")));

    // bmAttributes is the configuration descriptor's attribute bitmap, not a
    // boolean: bit 6 = self-powered, bit 5 = remote wakeup.
    bool attrOk = false;
    const uint bmAttributes = d.attr(QStringLiteral("bmAttributes")).toUInt(&attrOk, 16);
    if (attrOk) {
        g.add(QStringLiteral("Power source"),
              (bmAttributes & 0x40) ? QStringLiteral("Self-powered")
                                    : QStringLiteral("Bus-powered"));
        g.add(QStringLiteral("Remote wakeup"),
              (bmAttributes & 0x20) ? QStringLiteral("Supported")
                                    : QStringLiteral("Not supported"));
    }
    g.add(QStringLiteral("Autosuspend delay (ms)"),
          d.attr(QStringLiteral("power/autosuspend_delay_ms")));
    g.add(QStringLiteral("Removable"), d.attr(QStringLiteral("removable")));
    g.add(QStringLiteral("LPM (link power mgmt)"), d.attr(QStringLiteral("usb2_lpm_permit")));
}

void addUsbInterfaceDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Interface number"), d.attr(QStringLiteral("bInterfaceNumber")));
    g.add(QStringLiteral("Alternate setting"), d.attr(QStringLiteral("bAlternateSetting")));
    g.add(QStringLiteral("Endpoints"), d.attr(QStringLiteral("bNumEndpoints")));
    g.add(QStringLiteral("Interface class"), d.classDescription);
    g.add(QStringLiteral("Supports autosuspend"),
          yesNo(d.attr(QStringLiteral("supports_autosuspend"))));

    // Endpoints are child directories named ep_XX.
    QStringList endpoints;
    for (const QString &name : Sysfs::subdirs(d.sysPath)) {
        if (!name.startsWith(QLatin1String("ep_")))
            continue;
        const QString dir = d.sysPath + QLatin1Char('/') + name;
        endpoints << QStringLiteral("%1: %2, %3, interval %4, wMaxPacketSize %5")
                         .arg(name,
                              Sysfs::read(dir, QStringLiteral("direction")),
                              Sysfs::read(dir, QStringLiteral("type")),
                              Sysfs::read(dir, QStringLiteral("interval")),
                              Sysfs::read(dir, QStringLiteral("wMaxPacketSize")));
    }
    for (const QString &ep : endpoints)
        g.add(QStringLiteral("Endpoint"), ep);
}

void addBlockDetails(const DeviceInfo &d, PropertyGroup &g)
{
    const qulonglong sectors = Sysfs::readNumber(d.sysPath, QStringLiteral("size"));
    if (sectors)
        g.add(QStringLiteral("Capacity"), Sysfs::formatSectors(sectors));
    g.add(QStringLiteral("Sectors (512-byte units)"),
          sectors ? Sysfs::groupDigits(sectors) : QString());
    g.add(QStringLiteral("Logical block size"), d.attr(QStringLiteral("queue/logical_block_size")));
    g.add(QStringLiteral("Physical block size"),
          d.attr(QStringLiteral("queue/physical_block_size")));
    g.add(QStringLiteral("Rotational"), yesNo(d.attr(QStringLiteral("queue/rotational"))));
    g.add(QStringLiteral("Removable"), yesNo(d.attr(QStringLiteral("removable"))));
    g.add(QStringLiteral("Read-only"), yesNo(d.attr(QStringLiteral("ro"))));
    g.add(QStringLiteral("Scheduler"), d.attr(QStringLiteral("queue/scheduler")));
    g.add(QStringLiteral("Queue depth"), d.attr(QStringLiteral("queue/nr_requests")));
    g.add(QStringLiteral("Max sectors per request"), d.attr(QStringLiteral("queue/max_sectors_kb")));
    g.add(QStringLiteral("Discard granularity"),
          d.attr(QStringLiteral("queue/discard_granularity")));
    g.add(QStringLiteral("Write cache"), d.attr(QStringLiteral("queue/write_cache")));
    g.add(QStringLiteral("Model"), Sysfs::read(d.sysPath + QStringLiteral("/device/model")));
    g.add(QStringLiteral("Vendor"), Sysfs::read(d.sysPath + QStringLiteral("/device/vendor")));
    g.add(QStringLiteral("Firmware revision"),
          Sysfs::read(d.sysPath + QStringLiteral("/device/rev")));
    g.add(QStringLiteral("Serial"), Sysfs::read(d.sysPath + QStringLiteral("/device/serial")));
    g.add(QStringLiteral("WWID"), Sysfs::read(d.sysPath + QStringLiteral("/wwid")));
    if (!d.attr(QStringLiteral("partition")).isEmpty()) {
        g.add(QStringLiteral("Partition number"), d.attr(QStringLiteral("partition")));
        g.add(QStringLiteral("Start sector"), d.attr(QStringLiteral("start")));
    }
}

void addNetDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Interface name"), d.kernelName);
    g.add(QStringLiteral("MAC address"), d.attr(QStringLiteral("address")));
    g.add(QStringLiteral("Permanent MAC"), d.attr(QStringLiteral("perm_address")));
    g.add(QStringLiteral("Broadcast address"), d.attr(QStringLiteral("broadcast")));
    g.add(QStringLiteral("Operational state"), d.attr(QStringLiteral("operstate")));
    g.add(QStringLiteral("Carrier"), yesNo(d.attr(QStringLiteral("carrier"))));
    const QString speed = d.attr(QStringLiteral("speed"));
    g.add(QStringLiteral("Link speed"),
          (speed.isEmpty() || speed == QLatin1String("-1"))
              ? QString()
              : QStringLiteral("%1 Mbit/s").arg(speed));
    g.add(QStringLiteral("Duplex"), d.attr(QStringLiteral("duplex")));
    g.add(QStringLiteral("MTU"), d.attr(QStringLiteral("mtu")));
    g.add(QStringLiteral("Interface index"), d.attr(QStringLiteral("ifindex")));
    g.add(QStringLiteral("Link mode"), d.attr(QStringLiteral("link_mode")));
    g.add(QStringLiteral("Transmit queues"), d.attr(QStringLiteral("tx_queue_len")));
    g.add(QStringLiteral("Device type (ARPHRD)"), d.attr(QStringLiteral("type")));
    g.add(QStringLiteral("Wireless"),
          Sysfs::exists(d.sysPath + QStringLiteral("/phy80211")) ? QStringLiteral("Yes")
                                                                 : QStringLiteral("No"));

    // Traffic counters make the pane immediately useful.
    const QString stats = d.sysPath + QStringLiteral("/statistics");
    if (QFileInfo(stats).isDir()) {
        const qulonglong rxBytes = Sysfs::readNumber(stats, QStringLiteral("rx_bytes"));
        const qulonglong txBytes = Sysfs::readNumber(stats, QStringLiteral("tx_bytes"));
        g.add(QStringLiteral("Received"), Sysfs::formatBytes(rxBytes));
        g.add(QStringLiteral("Transmitted"), Sysfs::formatBytes(txBytes));
        g.add(QStringLiteral("Receive errors"), Sysfs::read(stats, QStringLiteral("rx_errors")));
        g.add(QStringLiteral("Transmit errors"), Sysfs::read(stats, QStringLiteral("tx_errors")));
        g.add(QStringLiteral("Dropped (rx/tx)"),
              QStringLiteral("%1 / %2").arg(Sysfs::read(stats, QStringLiteral("rx_dropped")),
                                            Sysfs::read(stats, QStringLiteral("tx_dropped"))));
    }
}

void addInputDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Device name"), d.attr(QStringLiteral("name")));
    g.add(QStringLiteral("Physical path"), d.attr(QStringLiteral("phys")));
    g.add(QStringLiteral("Unique identifier"), d.attr(QStringLiteral("uniq")));
    g.add(QStringLiteral("Bus type"), d.attr(QStringLiteral("id/bustype")));
    g.add(QStringLiteral("Vendor"), d.attr(QStringLiteral("id/vendor")));
    g.add(QStringLiteral("Product"), d.attr(QStringLiteral("id/product")));
    g.add(QStringLiteral("Version"), d.attr(QStringLiteral("id/version")));
    g.add(QStringLiteral("Properties bitmask"), d.attr(QStringLiteral("properties")));

    // Decode the event-type bitmask into readable names.
    struct EvBit { int bit; const char *name; };
    static const EvBit kEvents[] = {
        {0x00, "EV_SYN (synchronisation)"}, {0x01, "EV_KEY (keys and buttons)"},
        {0x02, "EV_REL (relative axes)"},   {0x03, "EV_ABS (absolute axes)"},
        {0x04, "EV_MSC (miscellaneous)"},   {0x05, "EV_SW (switches)"},
        {0x11, "EV_LED (indicators)"},      {0x12, "EV_SND (sound)"},
        {0x14, "EV_REP (autorepeat)"},      {0x15, "EV_FF (force feedback)"},
        {0x16, "EV_PWR (power)"},
    };
    const QString ev = d.attr(QStringLiteral("capabilities/ev"));
    QStringList supported;
    for (const EvBit &e : kEvents) {
        if (Classifier::testCapabilityBit(ev, e.bit))
            supported << QLatin1String(e.name);
    }
    if (!supported.isEmpty())
        g.add(QStringLiteral("Supported event types"), supported.join(QStringLiteral(", ")));

    g.add(QStringLiteral("Key capability mask"), d.attr(QStringLiteral("capabilities/key")));
    g.add(QStringLiteral("Relative axis mask"), d.attr(QStringLiteral("capabilities/rel")));
    g.add(QStringLiteral("Absolute axis mask"), d.attr(QStringLiteral("capabilities/abs")));
    g.add(QStringLiteral("LED mask"), d.attr(QStringLiteral("capabilities/led")));
    g.add(QStringLiteral("Switch mask"), d.attr(QStringLiteral("capabilities/sw")));
}

void addCpuDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Online"), yesNo(d.attr(QStringLiteral("online"))));
    g.add(QStringLiteral("Physical package ID"),
          d.attr(QStringLiteral("topology/physical_package_id")));
    g.add(QStringLiteral("Core ID"), d.attr(QStringLiteral("topology/core_id")));
    g.add(QStringLiteral("Core siblings"), d.attr(QStringLiteral("topology/core_siblings_list")));
    g.add(QStringLiteral("Thread siblings"),
          d.attr(QStringLiteral("topology/thread_siblings_list")));
    g.add(QStringLiteral("Cluster ID"), d.attr(QStringLiteral("topology/cluster_id")));
    g.add(QStringLiteral("Current frequency (kHz)"),
          d.attr(QStringLiteral("cpufreq/scaling_cur_freq")));
    g.add(QStringLiteral("Minimum frequency (kHz)"),
          d.attr(QStringLiteral("cpufreq/cpuinfo_min_freq")));
    g.add(QStringLiteral("Maximum frequency (kHz)"),
          d.attr(QStringLiteral("cpufreq/cpuinfo_max_freq")));
    g.add(QStringLiteral("Governor"), d.attr(QStringLiteral("cpufreq/scaling_governor")));
    g.add(QStringLiteral("Driver"), d.attr(QStringLiteral("cpufreq/scaling_driver")));

    const QString cacheRoot = d.sysPath + QStringLiteral("/cache");
    for (const QString &index : Sysfs::subdirs(cacheRoot)) {
        if (!index.startsWith(QLatin1String("index")))
            continue;
        const QString dir = cacheRoot + QLatin1Char('/') + index;
        g.add(QStringLiteral("Cache L%1 %2")
                  .arg(Sysfs::read(dir, QStringLiteral("level")),
                       Sysfs::read(dir, QStringLiteral("type"))),
              QStringLiteral("%1, %2-way, line %3 B, shared with %4")
                  .arg(Sysfs::read(dir, QStringLiteral("size")),
                       Sysfs::read(dir, QStringLiteral("ways_of_associativity")),
                       Sysfs::read(dir, QStringLiteral("coherency_line_size")),
                       Sysfs::read(dir, QStringLiteral("shared_cpu_list"))));
    }
}

void addMonitorDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Connection status"), d.attr(QStringLiteral("status")));
    g.add(QStringLiteral("Enabled"), d.attr(QStringLiteral("enabled")));
    g.add(QStringLiteral("DPMS state"), d.attr(QStringLiteral("dpms")));
    g.add(QStringLiteral("Available modes"), d.attr(QStringLiteral("modes")));

    if (!d.edid || !d.edid->valid) {
        g.add(QStringLiteral("EDID"),
              QStringLiteral("Not available (display disconnected or EDID unreadable)"));
        return;
    }

    const EdidInfo &e = *d.edid;
    g.add(QStringLiteral("Monitor name"), e.monitorName);
    g.add(QStringLiteral("Manufacturer"),
          QStringLiteral("%1 (%2)").arg(e.manufacturerName.isEmpty()
                                            ? QStringLiteral("unknown")
                                            : e.manufacturerName,
                                        e.manufacturerId));
    g.add(QStringLiteral("Product code"),
          QStringLiteral("0x%1").arg(e.productCode, 4, 16, QLatin1Char('0')));
    g.add(QStringLiteral("Serial number"),
          e.serialText.isEmpty() ? QString::number(e.serialNumber) : e.serialText);
    g.add(QStringLiteral("Manufactured"),
          e.manufactureYear ? QStringLiteral("week %1 of %2")
                                  .arg(e.manufactureWeek)
                                  .arg(e.manufactureYear)
                            : QString());
    g.add(QStringLiteral("EDID version"), e.edidVersion);
    g.add(QStringLiteral("Input type"),
          e.digitalInput ? QStringLiteral("Digital") : QStringLiteral("Analogue"));
    if (e.widthMm && e.heightMm) {
        g.add(QStringLiteral("Physical size"),
              QStringLiteral("%1 × %2 mm  (%3\" diagonal)")
                  .arg(e.widthMm)
                  .arg(e.heightMm)
                  .arg(e.diagonalInches, 0, 'f', 1));
    }
    if (e.preferredWidth) {
        g.add(QStringLiteral("Preferred mode"),
              QStringLiteral("%1 × %2 @ %3 Hz  (%4 MHz pixel clock)")
                  .arg(e.preferredWidth)
                  .arg(e.preferredHeight)
                  .arg(e.preferredRefreshHz, 0, 'f', 2)
                  .arg(e.pixelClockMHz, 0, 'f', 2));
    }
    if (e.gamma > 0)
        g.add(QStringLiteral("Gamma"), QString::number(e.gamma, 'f', 2));
    g.add(QStringLiteral("Features"), e.featureFlags.join(QStringLiteral(", ")));
    g.add(QStringLiteral("Supported modes"), e.standardModes.join(QStringLiteral(", ")));
    for (const QString &text : e.textDescriptors)
        g.add(QStringLiteral("Descriptor"), text);
    g.add(QStringLiteral("Extension blocks"), QString::number(e.extensionBlocks));
    g.add(QStringLiteral("Checksum"),
          e.checksumOk ? QStringLiteral("Valid") : QStringLiteral("INVALID"));
}

void addSensorDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Chip name"), d.attr(QStringLiteral("name")));

    // hwmon exposes tempN_input in milli-degrees, inN_input in millivolts, etc.
    const auto attrs = d.attrs;
    for (auto it = attrs.cbegin(); it != attrs.cend(); ++it) {
        const QString &key = it.key();
        bool ok = false;
        const double raw = it.value().toDouble(&ok);
        if (!ok)
            continue;
        if (key.startsWith(QLatin1String("temp")) && key.endsWith(QLatin1String("_input")))
            g.add(key, QStringLiteral("%1 °C").arg(raw / 1000.0, 0, 'f', 1));
        else if (key.startsWith(QLatin1String("in")) && key.endsWith(QLatin1String("_input")))
            g.add(key, QStringLiteral("%1 V").arg(raw / 1000.0, 0, 'f', 3));
        else if (key.startsWith(QLatin1String("fan")) && key.endsWith(QLatin1String("_input")))
            g.add(key, QStringLiteral("%1 rpm").arg(raw, 0, 'f', 0));
        else if (key.startsWith(QLatin1String("power")) && key.endsWith(QLatin1String("_input")))
            g.add(key, QStringLiteral("%1 W").arg(raw / 1e6, 0, 'f', 2));
        else if (key.startsWith(QLatin1String("curr")) && key.endsWith(QLatin1String("_input")))
            g.add(key, QStringLiteral("%1 A").arg(raw / 1000.0, 0, 'f', 3));
    }
}

void addPowerSupplyDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Type"), d.attr(QStringLiteral("type")));
    g.add(QStringLiteral("Present"), yesNo(d.attr(QStringLiteral("present"))));
    g.add(QStringLiteral("Status"), d.attr(QStringLiteral("status")));
    g.add(QStringLiteral("Online"), yesNo(d.attr(QStringLiteral("online"))));
    g.add(QStringLiteral("Technology"), d.attr(QStringLiteral("technology")));
    g.add(QStringLiteral("Manufacturer"), d.attr(QStringLiteral("manufacturer")));
    g.add(QStringLiteral("Model"), d.attr(QStringLiteral("model_name")));
    g.add(QStringLiteral("Serial"), d.attr(QStringLiteral("serial_number")));
    g.add(QStringLiteral("Capacity"),
          d.attr(QStringLiteral("capacity")).isEmpty()
              ? QString()
              : QStringLiteral("%1 %%").arg(d.attr(QStringLiteral("capacity"))));
    g.add(QStringLiteral("Capacity level"), d.attr(QStringLiteral("capacity_level")));
    g.add(QStringLiteral("Cycle count"), d.attr(QStringLiteral("cycle_count")));

    auto micro = [&](const QString &attr, const QString &label, const QString &unit) {
        bool ok = false;
        const double v = d.attr(attr).toDouble(&ok);
        if (ok)
            g.add(label, QStringLiteral("%1 %2").arg(v / 1e6, 0, 'f', 3).arg(unit));
    };
    micro(QStringLiteral("voltage_now"), QStringLiteral("Voltage"), QStringLiteral("V"));
    micro(QStringLiteral("voltage_min_design"), QStringLiteral("Design voltage"),
          QStringLiteral("V"));
    micro(QStringLiteral("current_now"), QStringLiteral("Current"), QStringLiteral("A"));
    micro(QStringLiteral("charge_now"), QStringLiteral("Charge"), QStringLiteral("Ah"));
    micro(QStringLiteral("charge_full"), QStringLiteral("Charge when full"), QStringLiteral("Ah"));
    micro(QStringLiteral("charge_full_design"), QStringLiteral("Design charge"),
          QStringLiteral("Ah"));
    micro(QStringLiteral("energy_now"), QStringLiteral("Energy"), QStringLiteral("Wh"));
    micro(QStringLiteral("energy_full"), QStringLiteral("Energy when full"), QStringLiteral("Wh"));
    micro(QStringLiteral("energy_full_design"), QStringLiteral("Design energy"),
          QStringLiteral("Wh"));

    // Health as a percentage of the design capacity is the number people want.
    bool okFull = false, okDesign = false;
    const double full = d.attr(QStringLiteral("energy_full")).toDouble(&okFull);
    const double design = d.attr(QStringLiteral("energy_full_design")).toDouble(&okDesign);
    if (okFull && okDesign && design > 0)
        g.add(QStringLiteral("Health"),
              QStringLiteral("%1 %% of design capacity").arg(100.0 * full / design, 0, 'f', 1));
}

void addThermalDetails(const DeviceInfo &d, PropertyGroup &g)
{
    g.add(QStringLiteral("Zone type"), d.attr(QStringLiteral("type")));
    bool ok = false;
    const double temp = d.attr(QStringLiteral("temp")).toDouble(&ok);
    if (ok)
        g.add(QStringLiteral("Temperature"), QStringLiteral("%1 °C").arg(temp / 1000.0, 0, 'f', 1));
    g.add(QStringLiteral("Policy"), d.attr(QStringLiteral("policy")));
    g.add(QStringLiteral("Available policies"), d.attr(QStringLiteral("available_policies")));
    g.add(QStringLiteral("Cooling state"), d.attr(QStringLiteral("cur_state")));
    g.add(QStringLiteral("Maximum cooling state"), d.attr(QStringLiteral("max_state")));

    for (auto it = d.attrs.cbegin(); it != d.attrs.cend(); ++it) {
        if (!it.key().startsWith(QLatin1String("trip_point_")))
            continue;
        if (it.key().endsWith(QLatin1String("_temp"))) {
            bool tok = false;
            const double t = it.value().toDouble(&tok);
            g.add(it.key(), tok ? QStringLiteral("%1 °C").arg(t / 1000.0, 0, 'f', 1) : it.value());
        } else {
            g.add(it.key(), it.value());
        }
    }
}

} // namespace

QString sectionTitle(Section section)
{
    switch (section) {
    case Section::Identification:  return QStringLiteral("Identification");
    case Section::BusDetails:      return QStringLiteral("Bus details");
    case Section::Driver:          return QStringLiteral("Driver");
    case Section::Resources:       return QStringLiteral("Resources");
    case Section::Power:           return QStringLiteral("Power management");
    case Section::SysfsAttributes: return QStringLiteral("sysfs attributes");
    case Section::Uevent:          return QStringLiteral("Kernel uevent");
    case Section::Topology:        return QStringLiteral("Topology");
    }
    return {};
}

QStringList interruptLines(const DeviceInfo &device)
{
    QFile f(QStringLiteral("/proc/interrupts"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    // procfs reports size 0, so QTextStream::atEnd() is true straight away; the
    // file has to be read in one shot.
    const QStringList lines =
        QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty())
        return {};

    // Build the set of names the kernel might have registered the handler under.
    QStringList needles;
    if (!device.driver.isEmpty())
        needles << device.driver;
    if (!device.moduleName.isEmpty())
        needles << device.moduleName;
    if (!device.pciSlot.isEmpty())
        needles << device.pciSlot;
    if (!device.kernelName.isEmpty())
        needles << device.kernelName;
    for (const QString &node : device.devNodes)
        needles << QFileInfo(node).fileName();
    needles.removeDuplicates();
    if (needles.isEmpty())
        return {};

    QStringList matches;
    for (int i = 1; i < lines.size(); ++i) { // line 0 is the CPU column heading
        const QString &line = lines.at(i);
        // Only the tail of the line holds the handler names.
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QString tail = line.mid(colon);
        for (const QString &needle : needles) {
            if (tail.contains(needle)) {
                matches << line.simplified();
                break;
            }
        }
    }
    if (!matches.isEmpty())
        matches.prepend(lines.first().simplified());
    return matches;
}

QVector<PropertyGroup> groups(const DeviceInfo &d, Section section,
                              const DeviceScanner::Snapshot *snapshot)
{
    QVector<PropertyGroup> out;

    switch (section) {
    case Section::Identification: {
        PropertyGroup g{QStringLiteral("Identification"), {}};
        g.addAlways(QStringLiteral("Device name"), d.displayName);
        g.add(QStringLiteral("Manufacturer"), d.vendorName);
        g.add(QStringLiteral("Model"), d.modelName);
        g.add(QStringLiteral("OEM subsystem"), d.subsystemName);
        g.addAlways(QStringLiteral("Device class"), d.classDescription);
        g.addAlways(QStringLiteral("Category"), categoryTitle(d.category));
        g.addAlways(QStringLiteral("Bus type"), busTypeName(d.bus));
        g.add(QStringLiteral("Kernel subsystem"), d.subsystem);
        g.add(QStringLiteral("Kernel name"), d.kernelName);
        g.add(QStringLiteral("Location"), d.locationText);
        g.add(QStringLiteral("Serial number"), d.serial);
        g.add(QStringLiteral("Revision"), d.revision);
        out.append(g);

        PropertyGroup ids{QStringLiteral("Identifiers"), {}};
        ids.add(QStringLiteral("Hardware ID"), d.hardwareId);
        ids.add(QStringLiteral("Modalias"), d.modalias,
                QStringLiteral("The string the kernel matches against module aliases."));
        ids.add(QStringLiteral("sysfs path"), d.sysPath);
        ids.add(QStringLiteral("Parent sysfs path"), d.parentSysPath);
        ids.add(QStringLiteral("Device nodes"), d.devNodes.join(QStringLiteral("\n")));
        out.append(ids);

        PropertyGroup st{QStringLiteral("Status"), {}};
        st.addAlways(QStringLiteral("State"), deviceStatusName(d.status));
        st.addAlways(QStringLiteral("Details"), d.statusSummary());
        out.append(st);
        break;
    }

    case Section::BusDetails: {
        PropertyGroup g{QStringLiteral("%1 details").arg(busTypeName(d.bus)), {}};
        switch (d.bus) {
        case BusType::Pci:          addPciDetails(d, g); break;
        case BusType::Usb:          addUsbDetails(d, g); break;
        case BusType::UsbInterface: addUsbInterfaceDetails(d, g); break;
        case BusType::Block:        addBlockDetails(d, g); break;
        case BusType::Net:          addNetDetails(d, g); break;
        case BusType::Input:        addInputDetails(d, g); break;
        case BusType::Cpu:          addCpuDetails(d, g); break;
        case BusType::Drm:          addMonitorDetails(d, g); break;
        case BusType::Hwmon:        addSensorDetails(d, g); break;
        case BusType::PowerSupply:  addPowerSupplyDetails(d, g); break;
        case BusType::Thermal:      addThermalDetails(d, g); break;
        default:
            g.add(QStringLiteral("Note"),
                  QStringLiteral("This bus has no specialised decoder; see the sysfs "
                                 "attributes page for the raw values."));
            break;
        }
        out.append(g);

        if (d.bus == BusType::Acpi || d.bus == BusType::Pnp || d.bus == BusType::Platform) {
            PropertyGroup fw{QStringLiteral("Firmware description"), {}};
            fw.add(QStringLiteral("Hardware ID"), d.hardwareId);
            fw.add(QStringLiteral("Interpreted as"), Classifier::describePnpId(d.hardwareId));
            fw.add(QStringLiteral("ACPI path"), d.attr(QStringLiteral("path")));
            fw.add(QStringLiteral("ACPI status"), d.attr(QStringLiteral("status")));
            fw.add(QStringLiteral("Compatible IDs"), d.attr(QStringLiteral("hid")));
            fw.add(QStringLiteral("Device-tree compatible"),
                   Sysfs::read(d.sysPath + QStringLiteral("/of_node/compatible")));
            fw.add(QStringLiteral("Resources (ACPI _CRS)"),
                   Sysfs::read(d.sysPath + QStringLiteral("/resource_in_use")));
            out.append(fw);
        }
        break;
    }

    case Section::Driver: {
        PropertyGroup g{QStringLiteral("Bound driver"), {}};
        g.addAlways(QStringLiteral("Driver"),
                    d.hasDriver ? d.driver : QStringLiteral("(none bound)"));
        g.add(QStringLiteral("Driver sysfs path"), d.driverPath);
        g.add(QStringLiteral("Kernel module"), d.moduleName);
        g.addAlways(QStringLiteral("Modalias"), d.modalias);
        if (!d.hasDriver) {
            g.addAlways(QStringLiteral("Hint"),
                        QStringLiteral("Search for a module with:  modprobe -c | grep -i '%1'")
                            .arg(d.modalias.left(24)));
        }
        out.append(g);

        if (!d.moduleName.isEmpty()) {
            const QString mod = QStringLiteral("/sys/module/") + d.moduleName;
            PropertyGroup m{QStringLiteral("Module %1").arg(d.moduleName), {}};
            m.add(QStringLiteral("Version"), Sysfs::read(mod, QStringLiteral("version")));
            m.add(QStringLiteral("Source version"), Sysfs::read(mod, QStringLiteral("srcversion")));
            m.add(QStringLiteral("Reference count"), Sysfs::read(mod, QStringLiteral("refcnt")));
            m.add(QStringLiteral("Init state"), Sysfs::read(mod, QStringLiteral("initstate")));
            m.add(QStringLiteral("Taint"), Sysfs::read(mod, QStringLiteral("taint")));
            const qulonglong core = Sysfs::readNumber(mod, QStringLiteral("coresize"));
            if (core)
                m.add(QStringLiteral("Core size"), Sysfs::formatBytes(core));
            const QStringList holders = Sysfs::subdirs(mod + QStringLiteral("/holders"), true);
            if (!holders.isEmpty())
                m.add(QStringLiteral("Held by"), holders.join(QStringLiteral(", ")));
            out.append(m);

            const QString paramDir = mod + QStringLiteral("/parameters");
            const auto params = Sysfs::readAttributes(paramDir);
            if (!params.isEmpty()) {
                PropertyGroup p{QStringLiteral("Module parameters"), {}};
                for (auto it = params.cbegin(); it != params.cend(); ++it)
                    p.add(it.key(), it.value());
                out.append(p);
            }
        }

        PropertyGroup links{QStringLiteral("Related kernel objects"), {}};
        for (const QString &link : d.sysfsLinks) {
            const int arrow = link.indexOf(QStringLiteral(" -> "));
            if (arrow > 0)
                links.add(link.left(arrow), link.mid(arrow + 4));
        }
        if (!links.isEmpty())
            out.append(links);
        break;
    }

    case Section::Resources: {
        PropertyGroup g{QStringLiteral("Assigned resources"), {}};
        if (d.resources.isEmpty()) {
            g.addAlways(QStringLiteral("Resources"),
                        QStringLiteral("This device does not claim any I/O, memory or interrupt "
                                       "resources of its own."));
        } else {
            for (const DeviceResource &r : d.resources) {
                QString label = r.kindName();
                if (!r.note.isEmpty())
                    label += QStringLiteral(" — %1").arg(r.note);
                g.add(label, r.rangeText());
            }
        }
        out.append(g);

        if (!d.resources.isEmpty()) {
            PropertyGroup flags{QStringLiteral("Resource flags"), {}};
            for (const DeviceResource &r : d.resources) {
                if (r.kind == DeviceResource::Irq)
                    continue;
                flags.add(QStringLiteral("%1 %2").arg(r.kindName()).arg(r.index),
                          r.flagsText());
            }
            if (!flags.isEmpty())
                out.append(flags);
        }

        const QStringList irqs = interruptLines(d);
        if (!irqs.isEmpty()) {
            PropertyGroup g2{QStringLiteral("/proc/interrupts"), {}};
            for (int i = 0; i < irqs.size(); ++i) {
                g2.add(i == 0 ? QStringLiteral("Header") : QStringLiteral("Line %1").arg(i),
                       irqs.at(i));
            }
            out.append(g2);
        }

        PropertyGroup iommu{QStringLiteral("IOMMU"), {}};
        const QString groupPath = Sysfs::linkTarget(d.sysPath + QStringLiteral("/iommu_group"));
        if (!groupPath.isEmpty()) {
            iommu.add(QStringLiteral("IOMMU group"), QFileInfo(groupPath).fileName());
            const QStringList members =
                Sysfs::subdirs(groupPath + QStringLiteral("/devices"), true);
            iommu.add(QStringLiteral("Group members"), members.join(QStringLiteral(", ")));
            iommu.add(QStringLiteral("Group path"), groupPath);
        }
        if (!iommu.isEmpty())
            out.append(iommu);
        break;
    }

    case Section::Power: {
        PropertyGroup g{QStringLiteral("Runtime power management"), {}};
        const auto power = Sysfs::readAttributes(d.sysPath + QStringLiteral("/power"));
        if (power.isEmpty()) {
            g.addAlways(QStringLiteral("Runtime PM"),
                        QStringLiteral("This device does not expose power management state."));
        } else {
            for (auto it = power.cbegin(); it != power.cend(); ++it)
                g.add(it.key(), it.value());
        }
        out.append(g);

        // Wakeup capability lives in a nested directory.
        const QStringList wakeups = Sysfs::subdirs(d.sysPath + QStringLiteral("/wakeup"));
        for (const QString &w : wakeups) {
            const auto attrs = Sysfs::readAttributes(d.sysPath + QStringLiteral("/wakeup/") + w);
            if (attrs.isEmpty())
                continue;
            PropertyGroup wg{QStringLiteral("Wakeup source %1").arg(w), {}};
            for (auto it = attrs.cbegin(); it != attrs.cend(); ++it)
                wg.add(it.key(), it.value());
            out.append(wg);
        }
        break;
    }

    case Section::SysfsAttributes: {
        PropertyGroup g{QStringLiteral("Attributes in %1").arg(d.sysPath), {}};
        for (auto it = d.attrs.cbegin(); it != d.attrs.cend(); ++it)
            g.add(it.key(), it.value());
        if (g.isEmpty())
            g.addAlways(QStringLiteral("Attributes"),
                        QStringLiteral("No readable scalar attributes."));
        out.append(g);

        PropertyGroup links{QStringLiteral("Symbolic links"), {}};
        QDir dir(d.sysPath);
        const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : entries) {
            if (!fi.isSymLink())
                continue;
            links.add(fi.fileName(), fi.symLinkTarget());
        }
        if (!links.isEmpty())
            out.append(links);

        PropertyGroup subs{QStringLiteral("Sub-objects"), {}};
        for (const QString &name : Sysfs::subdirs(d.sysPath)) {
            const QString sub = d.sysPath + QLatin1Char('/') + name;
            subs.add(name, Sysfs::isDeviceDir(sub) ? QStringLiteral("device")
                                                   : QStringLiteral("attribute group"));
        }
        if (!subs.isEmpty())
            out.append(subs);

        PropertyGroup skipped{QStringLiteral("Not shown"), {}};
        skipped.addAlways(
            QStringLiteral("Excluded"),
            QStringLiteral("Binary blobs (config, rom, edid, vpd) and write-only or "
                           "side-effecting attributes (remove, rescan, reset, bind) are "
                           "never read during enumeration."));
        out.append(skipped);
        break;
    }

    case Section::Uevent: {
        PropertyGroup g{QStringLiteral("uevent"), {}};
        for (auto it = d.uevent.cbegin(); it != d.uevent.cend(); ++it)
            g.add(it.key(), it.value());
        if (g.isEmpty())
            g.addAlways(QStringLiteral("uevent"), QStringLiteral("Empty."));
        out.append(g);
        break;
    }

    case Section::Topology: {
        PropertyGroup g{QStringLiteral("Position in the device tree"), {}};
        g.addAlways(QStringLiteral("This device"), d.displayName);
        if (snapshot) {
            if (const DevicePtr parent = snapshot->find(d.parentSysPath)) {
                g.add(QStringLiteral("Attached to"), parent->displayName);
                g.add(QStringLiteral("Parent location"), parent->locationText);
                g.add(QStringLiteral("Parent driver"), parent->driver);
            } else {
                g.add(QStringLiteral("Attached to"),
                      QStringLiteral("(root of a sysfs device hierarchy)"));
            }

            // Full path from the root, the way the connection view shows it.
            QStringList chain;
            QString path = d.parentSysPath;
            int guard = 0;
            while (!path.isEmpty() && guard++ < 32) {
                const DevicePtr p = snapshot->find(path);
                if (!p)
                    break;
                chain.prepend(p->displayName);
                path = p->parentSysPath;
            }
            if (!chain.isEmpty())
                g.add(QStringLiteral("Connection path"),
                      chain.join(QStringLiteral("  →  ")) + QStringLiteral("  →  ")
                          + d.displayName);
        }
        out.append(g);

        if (snapshot) {
            const auto kids = snapshot->children(d.sysPath);
            PropertyGroup c{QStringLiteral("Child devices (%1)").arg(kids.size()), {}};
            for (const DevicePtr &kid : kids) {
                c.add(kid->kernelName,
                      QStringLiteral("%1  [%2]")
                          .arg(kid->displayName,
                               kid->subsystem.isEmpty() ? QStringLiteral("no subsystem")
                                                        : kid->subsystem));
            }
            if (c.isEmpty())
                c.addAlways(QStringLiteral("Children"), QStringLiteral("None."));
            out.append(c);
        }

        PropertyGroup cls{QStringLiteral("Class interfaces"), {}};
        for (const QString &link : d.classLinks)
            cls.add(link.section(QLatin1Char('/'), 0, 0), link);
        if (!cls.isEmpty())
            out.append(cls);
        break;
    }
    }

    return out;
}

QVector<PropertyGroup> allGroups(const DeviceInfo &device,
                                 const DeviceScanner::Snapshot *snapshot)
{
    static const Section order[] = {
        Section::Identification, Section::BusDetails, Section::Driver,
        Section::Resources,      Section::Power,      Section::Topology,
        Section::Uevent,         Section::SysfsAttributes,
    };
    QVector<PropertyGroup> out;
    for (Section s : order)
        out += groups(device, s, snapshot);
    return out;
}

} // namespace DeviceDetail

// ---------------------------------------------------------------------- Report

namespace Report {

QString toPlainText(const DeviceScanner::Snapshot &snapshot, const SystemProfile &profile,
                    const Options &options)
{
    QStringList out;
    out << QStringLiteral("Linux Device Manager report")
        << QStringLiteral("Generated %1")
               .arg(QDateTime::currentDateTime().toString(Qt::ISODate))
        << QString();

    for (const PropertyGroup &g : profile.propertyGroups()) {
        if (g.isEmpty())
            continue;
        out << QStringLiteral("[%1]").arg(g.title);
        for (const PropertyItem &i : g.items)
            out << QStringLiteral("  %1: %2").arg(i.key, i.value);
        out << QString();
    }

    out << QStringLiteral("================================================================")
        << QStringLiteral("Devices")
        << QStringLiteral("================================================================")
        << QString();

    // Group by category so the report reads like the default view.
    QMap<QString, QVector<DevicePtr>> byCategory;
    for (const DevicePtr &d : snapshot.devices) {
        if (!options.includeHidden && Classifier::isPlumbing(*d))
            continue;
        byCategory[categoryTitle(d->category)].append(d);
    }

    for (auto it = byCategory.cbegin(); it != byCategory.cend(); ++it) {
        out << QStringLiteral("---- %1 (%2) ----").arg(it.key()).arg(it->size()) << QString();
        for (const DevicePtr &d : it.value()) {
            out << QStringLiteral("* %1").arg(d->displayName);
            for (const PropertyGroup &g : DeviceDetail::allGroups(*d, &snapshot)) {
                if (g.isEmpty())
                    continue;
                if (!options.includeSysfsAttributes
                    && g.title.startsWith(QStringLiteral("Attributes in")))
                    continue;
                if (!options.includeUevent && g.title == QStringLiteral("uevent"))
                    continue;
                out << QStringLiteral("    [%1]").arg(g.title);
                for (const PropertyItem &i : g.items)
                    out << QStringLiteral("      %1: %2").arg(i.key, i.value);
            }
            out << QString();
        }
    }

    return out.join(QLatin1Char('\n'));
}

QString toHtml(const DeviceScanner::Snapshot &snapshot, const SystemProfile &profile,
               const Options &options)
{
    QStringList out;
    out << QStringLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\">")
        << QStringLiteral("<title>Device report — %1</title>")
               .arg(profile.hostname.toHtmlEscaped())
        << QStringLiteral(
               "<style>"
               "body{font-family:system-ui,sans-serif;margin:2rem;max-width:70rem;"
               "color:#1a1a1a;background:#fff}"
               "h1{font-size:1.6rem}h2{font-size:1.25rem;margin-top:2rem;"
               "border-bottom:2px solid #ddd;padding-bottom:.25rem}"
               "h3{font-size:1rem;margin:1.25rem 0 .35rem}"
               "table{border-collapse:collapse;width:100%;margin:.35rem 0 1rem;font-size:.88rem}"
               "th,td{text-align:left;vertical-align:top;padding:.2rem .5rem;"
               "border-bottom:1px solid #eee}"
               "th{width:16rem;font-weight:600;color:#444}"
               "td{font-family:ui-monospace,monospace;word-break:break-word}"
               ".warn{color:#a05a00;font-weight:600}"
               "@media(prefers-color-scheme:dark){body{background:#151515;color:#e8e8e8}"
               "th{color:#bbb}th,td{border-color:#333}h2{border-color:#333}}"
               "</style></head><body>")
        << QStringLiteral("<h1>Device report — %1</h1>").arg(profile.prettyName.toHtmlEscaped())
        << QStringLiteral("<p>Generated %1</p>")
               .arg(QDateTime::currentDateTime().toString(Qt::ISODate));

    auto emitGroups = [&out](const QVector<PropertyGroup> &groups) {
        for (const PropertyGroup &g : groups) {
            if (g.isEmpty())
                continue;
            out << QStringLiteral("<h3>%1</h3><table>").arg(g.title.toHtmlEscaped());
            for (const PropertyItem &i : g.items) {
                out << QStringLiteral("<tr><th>%1</th><td>%2</td></tr>")
                           .arg(i.key.toHtmlEscaped(), i.value.toHtmlEscaped());
            }
            out << QStringLiteral("</table>");
        }
    };

    out << QStringLiteral("<h2>System</h2>");
    emitGroups(profile.propertyGroups());

    QMap<QString, QVector<DevicePtr>> byCategory;
    for (const DevicePtr &d : snapshot.devices) {
        if (!options.includeHidden && Classifier::isPlumbing(*d))
            continue;
        byCategory[categoryTitle(d->category)].append(d);
    }

    for (auto it = byCategory.cbegin(); it != byCategory.cend(); ++it) {
        out << QStringLiteral("<h2>%1 <small>(%2)</small></h2>")
                   .arg(it.key().toHtmlEscaped())
                   .arg(it->size());
        for (const DevicePtr &d : it.value()) {
            const bool problem = d->status == DeviceStatus::NoDriver;
            out << QStringLiteral("<h3%1>%2</h3>")
                       .arg(problem ? QStringLiteral(" class=\"warn\"") : QString(),
                            d->displayName.toHtmlEscaped());
            QVector<PropertyGroup> groups = DeviceDetail::allGroups(*d, &snapshot);
            if (!options.includeSysfsAttributes || !options.includeUevent) {
                QVector<PropertyGroup> filtered;
                for (const PropertyGroup &g : groups) {
                    if (!options.includeSysfsAttributes
                        && g.title.startsWith(QStringLiteral("Attributes in")))
                        continue;
                    if (!options.includeUevent && g.title == QStringLiteral("uevent"))
                        continue;
                    filtered.append(g);
                }
                groups = filtered;
            }
            emitGroups(groups);
        }
    }

    out << QStringLiteral("</body></html>");
    return out.join(QLatin1Char('\n'));
}

} // namespace Report
