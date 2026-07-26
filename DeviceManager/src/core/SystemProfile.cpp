#include "core/SystemProfile.h"

#include "core/SysfsUtil.h"

#include <QDir>
#include <QFile>
#include <QSysInfo>
#include <QTextStream>

namespace {

QString dmi(const QString &name, bool *restricted = nullptr)
{
    const QString path = QStringLiteral("/sys/class/dmi/id/") + name;
    const QString value = Sysfs::read(path);
    if (value.isEmpty() && restricted && QFile::exists(path)) {
        // The file exists but is 0400; that is the root-only case.
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            *restricted = true;
    }
    // Firmware routinely fills these with placeholders.
    static const QStringList junk = {
        QStringLiteral("To Be Filled By O.E.M."), QStringLiteral("To be filled by O.E.M."),
        QStringLiteral("System manufacturer"),    QStringLiteral("System Product Name"),
        QStringLiteral("Default string"),         QStringLiteral("Not Specified"),
        QStringLiteral("Unknown"),                QStringLiteral("None"),
        QStringLiteral("O.E.M."),                 QStringLiteral("N/A"),
    };
    return junk.contains(value, Qt::CaseInsensitive) ? QString() : value;
}

QString chassisTypeName(const QString &code)
{
    static const QHash<int, QString> names = {
        {1, QStringLiteral("Other")},          {2, QStringLiteral("Unknown")},
        {3, QStringLiteral("Desktop")},        {4, QStringLiteral("Low-profile desktop")},
        {5, QStringLiteral("Pizza box")},      {6, QStringLiteral("Mini tower")},
        {7, QStringLiteral("Tower")},          {8, QStringLiteral("Portable")},
        {9, QStringLiteral("Laptop")},         {10, QStringLiteral("Notebook")},
        {11, QStringLiteral("Handheld")},      {12, QStringLiteral("Docking station")},
        {13, QStringLiteral("All-in-one")},    {14, QStringLiteral("Subnotebook")},
        {15, QStringLiteral("Space-saving")},  {16, QStringLiteral("Lunch box")},
        {17, QStringLiteral("Main server chassis")}, {18, QStringLiteral("Expansion chassis")},
        {19, QStringLiteral("Sub chassis")},   {20, QStringLiteral("Bus expansion chassis")},
        {21, QStringLiteral("Peripheral chassis")}, {22, QStringLiteral("RAID chassis")},
        {23, QStringLiteral("Rack mount chassis")}, {24, QStringLiteral("Sealed-case PC")},
        {25, QStringLiteral("Multi-system chassis")}, {26, QStringLiteral("CompactPCI")},
        {27, QStringLiteral("AdvancedTCA")},   {28, QStringLiteral("Blade")},
        {29, QStringLiteral("Blade enclosure")}, {30, QStringLiteral("Tablet")},
        {31, QStringLiteral("Convertible")},   {32, QStringLiteral("Detachable")},
        {33, QStringLiteral("IoT gateway")},   {34, QStringLiteral("Embedded PC")},
        {35, QStringLiteral("Mini PC")},       {36, QStringLiteral("Stick PC")},
    };
    bool ok = false;
    const int value = code.toInt(&ok);
    if (!ok)
        return code;
    return names.value(value, QStringLiteral("Type %1").arg(value));
}

// procfs files report a size of 0, which makes QFile::atEnd() true immediately;
// they have to be slurped in one go instead of streamed line by line.
QStringList readProcLines(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

// Reads the first "key : value" match from /proc/cpuinfo.
QHash<QString, QString> firstCpuInfoBlock(int *logicalCount)
{
    QHash<QString, QString> out;

    int processors = 0;
    for (const QString &line : readProcLines(QStringLiteral("/proc/cpuinfo"))) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QString key = line.left(colon).trimmed();
        const QString value = line.mid(colon + 1).trimmed();
        if (key == QLatin1String("processor")) {
            ++processors;
            continue;
        }
        if (!out.contains(key))
            out.insert(key, value);
    }
    if (logicalCount)
        *logicalCount = processors;
    return out;
}

qulonglong meminfoValue(const QString &key)
{
    for (const QString &line : readProcLines(QStringLiteral("/proc/meminfo"))) {
        if (!line.startsWith(key))
            continue;
        const auto parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() >= 2)
            return parts.at(1).toULongLong() * 1024ull; // reported in kB
    }
    return 0;
}

QString formatUptime()
{
    const QString text = Sysfs::read(QStringLiteral("/proc/uptime"));
    const double seconds = text.section(QLatin1Char(' '), 0, 0).toDouble();
    if (seconds <= 0)
        return {};
    const qint64 total = static_cast<qint64>(seconds);
    const qint64 days = total / 86400;
    const qint64 hours = (total % 86400) / 3600;
    const qint64 minutes = (total % 3600) / 60;
    QStringList parts;
    if (days)
        parts << QStringLiteral("%1 day%2").arg(days).arg(days == 1 ? QString() : QStringLiteral("s"));
    if (hours)
        parts << QStringLiteral("%1 h").arg(hours);
    parts << QStringLiteral("%1 min").arg(minutes);
    return parts.join(QStringLiteral(" "));
}

// Cheap virtualisation detection without calling systemd-detect-virt.
QString detectVirtualization()
{
    const QString product = Sysfs::read(QStringLiteral("/sys/class/dmi/id/product_name"));
    const QString vendor = Sysfs::read(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    const QString combined = vendor + QLatin1Char(' ') + product;

    struct Hint { const char *needle; const char *name; };
    static const Hint hints[] = {
        {"KVM", "KVM"},                 {"QEMU", "QEMU/KVM"},
        {"VMware", "VMware"},           {"VirtualBox", "Oracle VirtualBox"},
        {"Bochs", "Bochs/QEMU"},        {"Xen", "Xen"},
        {"Microsoft Corporation Virtual", "Microsoft Hyper-V"},
        {"Parallels", "Parallels"},     {"Apple Virtualization", "Apple Virtualization"},
        {"Google Compute Engine", "Google Compute Engine"},
        {"Amazon EC2", "Amazon EC2"},   {"OpenStack", "OpenStack"},
    };
    for (const Hint &h : hints) {
        if (combined.contains(QLatin1String(h.needle), Qt::CaseInsensitive))
            return QLatin1String(h.name);
    }

    if (Sysfs::exists(QStringLiteral("/proc/xen")))
        return QStringLiteral("Xen");
    // hypervisor flag in cpuinfo is the generic signal.
    if (Sysfs::read(QStringLiteral("/proc/cpuinfo")).contains(QLatin1String(" hypervisor")))
        return QStringLiteral("Yes (hypervisor flag set)");
    if (!Sysfs::read(QStringLiteral("/sys/hypervisor/type")).isEmpty())
        return Sysfs::read(QStringLiteral("/sys/hypervisor/type"));
    return QStringLiteral("None detected (bare metal)");
}

} // namespace

SystemProfile SystemProfile::gather()
{
    SystemProfile p;

    // machineHostName avoids pulling in QtNetwork just for the host name.
    p.hostname = QSysInfo::machineHostName();

    bool restricted = false;
    p.systemVendor = dmi(QStringLiteral("sys_vendor"));
    p.productName = dmi(QStringLiteral("product_name"));
    p.productVersion = dmi(QStringLiteral("product_version"));
    p.productSerial = dmi(QStringLiteral("product_serial"), &restricted);
    p.productUuid = dmi(QStringLiteral("product_uuid"), &restricted);
    p.boardVendor = dmi(QStringLiteral("board_vendor"));
    p.boardName = dmi(QStringLiteral("board_name"));
    p.boardVersion = dmi(QStringLiteral("board_version"));
    p.biosVendor = dmi(QStringLiteral("bios_vendor"));
    p.biosVersion = dmi(QStringLiteral("bios_version"));
    p.biosDate = dmi(QStringLiteral("bios_date"));
    p.chassisType = chassisTypeName(dmi(QStringLiteral("chassis_type")));
    p.dmiRestricted = restricted;

    p.kernelName = QSysInfo::kernelType();
    p.kernelRelease = QSysInfo::kernelVersion();
    p.kernelVersion = Sysfs::read(QStringLiteral("/proc/sys/kernel/version"));
    p.architecture = QSysInfo::currentCpuArchitecture();
    p.distribution = QSysInfo::prettyProductName();
    p.uptime = formatUptime();

    int logical = 0;
    const auto cpu = firstCpuInfoBlock(&logical);
    p.cpuLogicalCount = logical;
    p.cpuModel = cpu.value(QStringLiteral("model name"));
    if (p.cpuModel.isEmpty())
        p.cpuModel = cpu.value(QStringLiteral("Processor"));
    if (p.cpuModel.isEmpty())
        p.cpuModel = cpu.value(QStringLiteral("cpu model"));
    p.cpuVendor = cpu.value(QStringLiteral("vendor_id"));
    p.cpuCoresPerSocket = cpu.value(QStringLiteral("cpu cores")).toInt();
    if (p.cpuCoresPerSocket > 0 && logical > 0) {
        p.cpuThreadsPerCore = qMax(1, logical / qMax(1, p.cpuCoresPerSocket));
        p.cpuPhysicalCount = qMax(1, logical / qMax(1, p.cpuCoresPerSocket * p.cpuThreadsPerCore));
    }
    if (const QString mhz = cpu.value(QStringLiteral("cpu MHz")); !mhz.isEmpty())
        p.cpuMaxMHz = mhz;
    // A trimmed flag list; the full set lives on the CPU nodes themselves.
    const QStringList flags = cpu.value(QStringLiteral("flags")).split(QLatin1Char(' '),
                                                                      Qt::SkipEmptyParts);
    static const QStringList notable = {
        QStringLiteral("vmx"),   QStringLiteral("svm"),  QStringLiteral("aes"),
        QStringLiteral("avx"),   QStringLiteral("avx2"), QStringLiteral("avx512f"),
        QStringLiteral("sse4_2"), QStringLiteral("sha_ni"), QStringLiteral("hypervisor"),
        QStringLiteral("smep"),  QStringLiteral("smap"), QStringLiteral("pcid"),
    };
    QStringList present;
    for (const QString &f : notable) {
        if (flags.contains(f))
            present << f;
    }
    p.cpuFlagsSummary = present.join(QStringLiteral(", "));

    // CPU0's cache hierarchy stands in for the package.
    const QString cacheRoot = QStringLiteral("/sys/devices/system/cpu/cpu0/cache");
    for (const QString &index : Sysfs::subdirs(cacheRoot)) {
        if (!index.startsWith(QLatin1String("index")))
            continue;
        const QString dir = cacheRoot + QLatin1Char('/') + index;
        const QString level = Sysfs::read(dir, QStringLiteral("level"));
        const QString type = Sysfs::read(dir, QStringLiteral("type"));
        const QString size = Sysfs::read(dir, QStringLiteral("size"));
        const QString ways = Sysfs::read(dir, QStringLiteral("ways_of_associativity"));
        if (level.isEmpty())
            continue;
        p.cpuCaches << QStringLiteral("L%1 %2: %3%4")
                           .arg(level, type, size,
                                ways.isEmpty() ? QString()
                                               : QStringLiteral(" (%1-way)").arg(ways));
    }

    p.memTotalBytes = meminfoValue(QStringLiteral("MemTotal:"));
    p.memAvailableBytes = meminfoValue(QStringLiteral("MemAvailable:"));
    p.memoryBlockCount =
        static_cast<int>(Sysfs::subdirs(QStringLiteral("/sys/devices/system/memory"))
                             .filter(QStringLiteral("memory"))
                             .size());

    p.virtualization = detectVirtualization();

    // Assemble the caption, mirroring how Device Manager labels the root.
    QStringList caption;
    if (!p.systemVendor.isEmpty())
        caption << p.systemVendor;
    if (!p.productName.isEmpty())
        caption << p.productName;
    if (caption.isEmpty() && !p.boardName.isEmpty())
        caption << p.boardName;
    p.prettyName = caption.isEmpty() ? p.hostname
                                     : QStringLiteral("%1 — %2").arg(p.hostname,
                                                                     caption.join(QLatin1Char(' ')));
    return p;
}

QVector<PropertyGroup> SystemProfile::propertyGroups() const
{
    QVector<PropertyGroup> groups;

    PropertyGroup system{QStringLiteral("System"), {}};
    system.add(QStringLiteral("Host name"), hostname);
    system.add(QStringLiteral("Manufacturer"), systemVendor);
    system.add(QStringLiteral("Product name"), productName);
    system.add(QStringLiteral("Product version"), productVersion);
    system.add(QStringLiteral("Chassis"), chassisType);
    system.add(QStringLiteral("Serial number"),
               productSerial.isEmpty()
                   ? (dmiRestricted ? QStringLiteral("(restricted — requires root)") : QString())
                   : productSerial);
    system.add(QStringLiteral("UUID"),
               productUuid.isEmpty()
                   ? (dmiRestricted ? QStringLiteral("(restricted — requires root)") : QString())
                   : productUuid);
    system.add(QStringLiteral("Virtualisation"), virtualization);
    system.add(QStringLiteral("Uptime"), uptime);
    groups.append(system);

    PropertyGroup board{QStringLiteral("Mainboard and firmware"), {}};
    board.add(QStringLiteral("Board manufacturer"), boardVendor);
    board.add(QStringLiteral("Board name"), boardName);
    board.add(QStringLiteral("Board version"), boardVersion);
    board.add(QStringLiteral("BIOS/UEFI vendor"), biosVendor);
    board.add(QStringLiteral("BIOS/UEFI version"), biosVersion);
    board.add(QStringLiteral("BIOS/UEFI date"), biosDate);
    board.add(QStringLiteral("Firmware interface"),
              Sysfs::exists(QStringLiteral("/sys/firmware/efi")) ? QStringLiteral("UEFI")
                                                                 : QStringLiteral("Legacy BIOS"));
    board.add(QStringLiteral("Secure Boot"),
              Sysfs::exists(QStringLiteral("/sys/firmware/efi/efivars"))
                  ? QStringLiteral("EFI variables present")
                  : QString());
    groups.append(board);

    PropertyGroup os{QStringLiteral("Operating system"), {}};
    os.add(QStringLiteral("Distribution"), distribution);
    os.add(QStringLiteral("Kernel"), QStringLiteral("%1 %2").arg(kernelName, kernelRelease));
    os.add(QStringLiteral("Kernel build"), kernelVersion);
    os.add(QStringLiteral("Architecture"), architecture);
    groups.append(os);

    PropertyGroup proc{QStringLiteral("Processor"), {}};
    proc.add(QStringLiteral("Model"), cpuModel);
    proc.add(QStringLiteral("Vendor"), cpuVendor);
    if (cpuLogicalCount)
        proc.add(QStringLiteral("Logical processors"), QString::number(cpuLogicalCount));
    if (cpuPhysicalCount)
        proc.add(QStringLiteral("Sockets"), QString::number(cpuPhysicalCount));
    if (cpuCoresPerSocket)
        proc.add(QStringLiteral("Cores per socket"), QString::number(cpuCoresPerSocket));
    if (cpuThreadsPerCore)
        proc.add(QStringLiteral("Threads per core"), QString::number(cpuThreadsPerCore));
    proc.add(QStringLiteral("Reported clock"),
             cpuMaxMHz.isEmpty() ? QString() : QStringLiteral("%1 MHz").arg(cpuMaxMHz));
    proc.add(QStringLiteral("Notable features"), cpuFlagsSummary);
    for (const QString &cache : cpuCaches)
        proc.add(QStringLiteral("Cache"), cache);
    groups.append(proc);

    PropertyGroup mem{QStringLiteral("Memory"), {}};
    if (memTotalBytes)
        mem.add(QStringLiteral("Total"), Sysfs::formatBytes(memTotalBytes));
    if (memAvailableBytes)
        mem.add(QStringLiteral("Available"), Sysfs::formatBytes(memAvailableBytes));
    if (memoryBlockCount)
        mem.add(QStringLiteral("Hot-plug blocks"), QString::number(memoryBlockCount));
    mem.add(QStringLiteral("Note"),
            QStringLiteral("Per-DIMM detail requires dmidecode, which needs root. "
                           "See the Tools tab."));
    groups.append(mem);

    PropertyGroup inventory{QStringLiteral("Inventory"), {}};
    if (deviceCount)
        inventory.add(QStringLiteral("Devices enumerated"), QString::number(deviceCount));
    inventory.add(QStringLiteral("Devices needing attention"), QString::number(problemCount));
    groups.append(inventory);

    return groups;
}
