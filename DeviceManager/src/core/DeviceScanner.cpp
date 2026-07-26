#include "core/DeviceScanner.h"

#include "core/Classifier.h"
#include "core/HwIds.h"
#include "core/SysfsUtil.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSet>

namespace {

constexpr int kMaxDepth = 24;

// Directories under a device that hold attributes rather than child devices.
bool isAttributeDir(const QString &name)
{
    static const QSet<QString> names = {
        QStringLiteral("power"),      QStringLiteral("driver"),
        QStringLiteral("subsystem"),  QStringLiteral("firmware_node"),
        QStringLiteral("of_node"),    QStringLiteral("iommu_group"),
        QStringLiteral("msi_irqs"),   QStringLiteral("link"),
        QStringLiteral("queue"),      QStringLiteral("holders"),
        QStringLiteral("slaves"),     QStringLiteral("integrity"),
        QStringLiteral("trace"),      QStringLiteral("capabilities"),
        QStringLiteral("id"),         QStringLiteral("statistics"),
        QStringLiteral("mq"),         QStringLiteral("bdi"),
        QStringLiteral("dev"),        QStringLiteral("cache"),
        QStringLiteral("topology"),   QStringLiteral("cpufreq"),
        QStringLiteral("cpuidle"),    QStringLiteral("crypto"),
        QStringLiteral("hwmon"),      // real hwmon devices live under class/hwmon too
    };
    return names.contains(name);
}

// Reads a nested attribute directory into the flat attrs map as "dir/name".
void readNestedAttributes(DeviceInfo &d, const QString &subdir)
{
    const QString full = d.sysPath + QLatin1Char('/') + subdir;
    if (!QFileInfo(full).isDir())
        return;
    const auto nested = Sysfs::readAttributes(full);
    for (auto it = nested.cbegin(); it != nested.cend(); ++it)
        d.attrs.insert(subdir + QLatin1Char('/') + it.key(), it.value());
}

void parseUevent(DeviceInfo &d)
{
    const QString text = Sysfs::read(d.sysPath, QStringLiteral("uevent"));
    if (text.isEmpty())
        return;
    const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        d.uevent.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }

    if (const QString devname = d.uevent.value(QStringLiteral("DEVNAME")); !devname.isEmpty()) {
        d.devNodes << (devname.startsWith(QLatin1Char('/'))
                           ? devname
                           : QStringLiteral("/dev/") + devname);
    }
    for (const QString &link :
         d.uevent.value(QStringLiteral("DEVLINKS")).split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        d.devNodes << link;
    }
    d.devNodes.removeDuplicates();
}

// PCI "resource" holds one "start end flags" triple per BAR.
void parseResources(DeviceInfo &d)
{
    const QString text = Sysfs::read(d.sysPath, QStringLiteral("resource"));
    if (!text.isEmpty()) {
        const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (int i = 0; i < lines.size(); ++i) {
            const auto parts = lines.at(i).simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() < 3)
                continue;
            bool ok1 = false, ok2 = false, ok3 = false;
            const quint64 start = parts.at(0).mid(2).toULongLong(&ok1, 16);
            const quint64 end = parts.at(1).mid(2).toULongLong(&ok2, 16);
            const quint64 flags = parts.at(2).mid(2).toULongLong(&ok3, 16);
            if (!ok1 || !ok2 || !ok3)
                continue;
            if (start == 0 && end == 0)
                continue; // unpopulated BAR

            DeviceResource r;
            r.index = i;
            r.start = start;
            r.end = end;
            r.flags = flags;
            if (flags & 0x100ull)
                r.kind = DeviceResource::IoPort;
            else if (flags & 0x200ull)
                r.kind = DeviceResource::Memory;
            else if (flags & 0x1000ull)
                r.kind = DeviceResource::BusRange;
            else
                r.kind = DeviceResource::Other;
            r.note = QStringLiteral("BAR %1").arg(i);
            d.resources.append(r);
        }
    }

    if (d.irq > 0) {
        DeviceResource r;
        r.kind = DeviceResource::Irq;
        r.start = r.end = static_cast<quint64>(d.irq);
        r.note = QStringLiteral("Legacy/assigned interrupt line");
        d.resources.prepend(r);
    }

    // MSI/MSI-X vectors appear as one directory entry per vector.
    const QStringList msi = Sysfs::subdirs(d.sysPath + QStringLiteral("/msi_irqs"), true);
    for (const QString &vec : msi) {
        DeviceResource r;
        r.kind = DeviceResource::Irq;
        bool ok = false;
        r.start = r.end = vec.toULongLong(&ok);
        if (!ok)
            continue;
        r.note = QStringLiteral("MSI/MSI-X vector (%1)")
                     .arg(Sysfs::read(d.sysPath + QStringLiteral("/msi_irqs/") + vec));
        d.resources.append(r);
    }
}

void readDriverInfo(DeviceInfo &d)
{
    const QString driverLink = d.sysPath + QStringLiteral("/driver");
    d.driverPath = Sysfs::linkTarget(driverLink);
    if (!d.driverPath.isEmpty()) {
        d.driver = QFileInfo(d.driverPath).fileName();
        d.hasDriver = !d.driver.isEmpty();
    }

    // The module can hang off either the device or the driver.
    d.moduleName = Sysfs::linkName(d.sysPath + QStringLiteral("/driver/module"));
    if (d.moduleName.isEmpty())
        d.moduleName = Sysfs::linkName(d.sysPath + QStringLiteral("/module"));
}

void readInterestingLinks(DeviceInfo &d)
{
    static const QStringList wanted = {
        QStringLiteral("iommu_group"), QStringLiteral("iommu"),
        QStringLiteral("firmware_node"), QStringLiteral("of_node"),
        QStringLiteral("physical_node"), QStringLiteral("port"),
        QStringLiteral("phy80211"), QStringLiteral("device"),
    };
    for (const QString &name : wanted) {
        const QString target = Sysfs::linkTarget(d.sysPath + QLatin1Char('/') + name);
        if (target.isEmpty())
            continue;
        d.sysfsLinks << QStringLiteral("%1 -> %2").arg(name, target);
    }
}

// Pulls in the nested attribute dirs that matter for classification/display.
void readBusSpecificExtras(DeviceInfo &d)
{
    switch (d.bus) {
    case BusType::Input:
        readNestedAttributes(d, QStringLiteral("capabilities"));
        readNestedAttributes(d, QStringLiteral("id"));
        break;
    case BusType::Block:
        readNestedAttributes(d, QStringLiteral("queue"));
        break;
    case BusType::Cpu:
        readNestedAttributes(d, QStringLiteral("topology"));
        readNestedAttributes(d, QStringLiteral("cpufreq"));
        break;
    case BusType::Pci:
        readNestedAttributes(d, QStringLiteral("link"));
        break;
    default:
        break;
    }
}

// Interface-class tags that let a composite USB device be categorised from its
// children, plus "wireless" for net devices behind a PHY.
void collectTags(const DevicePtr &d, QSet<QString> &tags)
{
    if (d->bus == BusType::UsbInterface) {
        switch (d->usbDeviceClass) {
        case 0x01: tags.insert(QStringLiteral("if-audio")); break;
        case 0x02: tags.insert(QStringLiteral("if-network")); break;
        case 0x03:
            tags.insert(QStringLiteral("if-hid"));
            if (d->usbDeviceProtocol == 1)
                tags.insert(QStringLiteral("if-keyboard"));
            else if (d->usbDeviceProtocol == 2)
                tags.insert(QStringLiteral("if-mouse"));
            break;
        case 0x07: tags.insert(QStringLiteral("if-printer")); break;
        case 0x08: tags.insert(QStringLiteral("if-storage")); break;
        case 0x0e: tags.insert(QStringLiteral("if-video")); break;
        case 0xe0: tags.insert(QStringLiteral("if-bluetooth")); break;
        default: break;
        }
    }
    if (d->bus == BusType::Net && Sysfs::exists(d->sysPath + QStringLiteral("/phy80211")))
        tags.insert(QStringLiteral("wireless"));
    if (d->subsystem == QLatin1String("ieee80211"))
        tags.insert(QStringLiteral("wireless"));
    if (d->subsystem == QLatin1String("bluetooth"))
        tags.insert(QStringLiteral("bluetooth"));
}

} // namespace

DeviceScanner::Snapshot DeviceScanner::scan(const QString &devicesRoot)
{
    QElapsedTimer timer;
    timer.start();

    Snapshot snap;

    // Warm the id tables once, off the UI thread.
    HwIds::instance().sourceFiles();

    // --- 1. depth-first walk, collecting device directories -----------------
    struct Frame {
        QString path;
        QString nearestDeviceParent;
        int depth;
    };
    QVector<Frame> stack;
    stack.append({devicesRoot, QString(), 0});

    while (!stack.isEmpty()) {
        const Frame frame = stack.takeLast();
        ++snap.visitedDirs;

        QString parentForChildren = frame.nearestDeviceParent;

        if (frame.depth > 0 && Sysfs::isDeviceDir(frame.path)) {
            auto d = std::make_shared<DeviceInfo>();
            d->sysPath = frame.path;
            d->kernelName = QFileInfo(frame.path).fileName();
            d->parentSysPath = frame.nearestDeviceParent;
            d->subsystem = Sysfs::linkName(frame.path + QStringLiteral("/subsystem"));
            d->attrs = Sysfs::readAttributes(frame.path);
            d->modalias = d->attrs.value(QStringLiteral("modalias"));

            parseUevent(*d);
            readDriverInfo(*d);
            readInterestingLinks(*d);

            d->bus = Classifier::identifyBus(*d);
            readBusSpecificExtras(*d);
            Classifier::describe(*d);
            parseResources(*d);

            snap.devices.append(d);
            snap.byPath.insert(d->sysPath, d);
            parentForChildren = d->sysPath;
        }

        if (frame.depth >= kMaxDepth)
            continue;

        // Push children in reverse so the walk visits them alphabetically.
        const QStringList kids = Sysfs::subdirs(frame.path);
        for (int i = kids.size() - 1; i >= 0; --i) {
            const QString &name = kids.at(i);
            if (isAttributeDir(name))
                continue;
            stack.append({frame.path + QLatin1Char('/') + name, parentForChildren,
                          frame.depth + 1});
        }
    }

    // --- 2. parent/child index ---------------------------------------------
    for (const DevicePtr &d : snap.devices) {
        if (d->parentSysPath.isEmpty() || !snap.byPath.contains(d->parentSysPath))
            snap.roots.append(d);
        else
            snap.childrenOf[d->parentSysPath].append(d);
    }

    // --- 3. propagate child information upwards ----------------------------
    // Walk deepest-first so a tag added to a child is visible to its parent.
    QVector<DevicePtr> byDepth = snap.devices;
    std::sort(byDepth.begin(), byDepth.end(), [](const DevicePtr &a, const DevicePtr &b) {
        return a->sysPath.count(QLatin1Char('/')) > b->sysPath.count(QLatin1Char('/'));
    });

    QHash<QString, QSet<QString>> subsystemsBelow;
    QHash<QString, QSet<QString>> tagsBelow;

    for (const DevicePtr &d : byDepth) {
        QSet<QString> subs = subsystemsBelow.value(d->sysPath);
        QSet<QString> tags = tagsBelow.value(d->sysPath);
        collectTags(d, tags);

        d->category = Classifier::categorise(*d, subs, tags);
        Classifier::determineStatus(*d);

        // Record which class devices live beneath this node, for the UI.
        for (const DevicePtr &child : snap.childrenOf.value(d->sysPath)) {
            if (!child->subsystem.isEmpty())
                d->classLinks << QStringLiteral("%1/%2").arg(child->subsystem, child->kernelName);
        }
        d->classLinks.removeDuplicates();

        if (!d->parentSysPath.isEmpty()) {
            QSet<QString> &parentSubs = subsystemsBelow[d->parentSysPath];
            parentSubs.unite(subs);
            if (!d->subsystem.isEmpty())
                parentSubs.insert(d->subsystem);
            tagsBelow[d->parentSysPath].unite(tags);
        }
    }

    snap.elapsedMs = timer.elapsed();
    return snap;
}
