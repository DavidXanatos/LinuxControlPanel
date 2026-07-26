#include "model/TreeBuilder.h"

#include "core/Classifier.h"
#include "core/SysfsUtil.h"

#include <QHash>
#include <QMap>
#include <algorithm>

namespace TreeBuilder {
namespace {

bool isVisible(const DevicePtr &d, const Options &options)
{
    if (!options.showHidden && Classifier::isPlumbing(*d))
        return false;
    return true;
}

std::unique_ptr<TreeItem> makeRoot(const SystemProfile &profile)
{
    auto root = std::make_unique<TreeItem>(TreeItem::Kind::Root, profile.prettyName);
    root->setCategory(Category::Computer);
    return root;
}

// ------------------------------------------------------------------ by type

void buildByType(TreeItem *root, const DeviceScanner::Snapshot &snap, const Options &options)
{
    // Bucket first so empty categories are never created.
    QMap<int, QVector<DevicePtr>> buckets;
    for (const DevicePtr &d : snap.devices) {
        if (!isVisible(d, options))
            continue;
        buckets[static_cast<int>(d->category)].append(d);
    }

    for (Category cat : orderedCategories()) {
        const auto it = buckets.constFind(static_cast<int>(cat));
        if (it == buckets.constEnd() || it->isEmpty())
            continue;

        TreeItem *folder = root->addFolder(categoryTitle(cat), cat);
        for (const DevicePtr &d : *it)
            folder->addDevice(d);
    }
}

// -------------------------------------------------------------- by connection

// Attaches d and its descendants under parentItem. Hidden devices are skipped
// but their visible children are pulled up so nothing disappears silently.
void attachRecursive(TreeItem *parentItem, const DevicePtr &d,
                     const DeviceScanner::Snapshot &snap, const Options &options)
{
    TreeItem *target = parentItem;
    if (isVisible(d, options))
        target = parentItem->addDevice(d);

    for (const DevicePtr &child : snap.childrenOf.value(d->sysPath))
        attachRecursive(target, child, snap, options);
}

void buildByConnection(TreeItem *root, const DeviceScanner::Snapshot &snap,
                       const Options &options)
{
    // sysfs roots are pci0000:00, platform, pnp0, LNXSYSTM:00, system, virtual...
    for (const DevicePtr &d : snap.roots)
        attachRecursive(root, d, snap, options);
}

// ------------------------------------------------------------------- by bus

void buildByBus(TreeItem *root, const DeviceScanner::Snapshot &snap, const Options &options)
{
    QMap<QString, QVector<DevicePtr>> buckets;
    for (const DevicePtr &d : snap.devices) {
        if (!isVisible(d, options))
            continue;
        const QString key = d->subsystem.isEmpty() ? QStringLiteral("(no subsystem)")
                                                   : d->subsystem;
        buckets[key].append(d);
    }

    for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
        TreeItem *folder = root->addFolder(
            QStringLiteral("%1  —  %2").arg(it.key(), busTypeName(it->first()->bus)),
            it->first()->category);
        for (const DevicePtr &d : it.value())
            folder->addDevice(d);
    }
}

// -------------------------------------------------------------- by resource

struct ResourceRow {
    DevicePtr device;
    QString label;
    quint64 sortKey;
};

void addResourceFolder(TreeItem *root, const QString &title, Category cat,
                       QVector<ResourceRow> rows)
{
    if (rows.isEmpty())
        return;
    std::stable_sort(rows.begin(), rows.end(),
                     [](const ResourceRow &a, const ResourceRow &b) { return a.sortKey < b.sortKey; });

    TreeItem *folder = root->addFolder(title, cat);
    for (const ResourceRow &r : rows)
        folder->addDevice(r.device, r.label);
}

void buildByResource(TreeItem *root, const DeviceScanner::Snapshot &snap, const Options &options)
{
    QVector<ResourceRow> irqs, memory, io, other;

    for (const DevicePtr &d : snap.devices) {
        if (!isVisible(d, options))
            continue;
        for (const DeviceResource &r : d->resources) {
            const QString label = QStringLiteral("%1    %2")
                                      .arg(r.rangeText(), d->displayName);
            ResourceRow row{d, label, r.start};
            switch (r.kind) {
            case DeviceResource::Irq:
                row.label = QStringLiteral("IRQ %1    %2")
                                .arg(r.start, 3)
                                .arg(d->displayName);
                irqs.append(row);
                break;
            case DeviceResource::Memory:
                memory.append(row);
                break;
            case DeviceResource::IoPort:
                io.append(row);
                break;
            default:
                other.append(row);
                break;
            }
        }
    }

    addResourceFolder(root, QStringLiteral("Interrupt request (IRQ)"), Category::SystemDevices,
                      irqs);
    addResourceFolder(root, QStringLiteral("Memory ranges"), Category::Memory, memory);
    addResourceFolder(root, QStringLiteral("Input/output (I/O) ranges"), Category::SystemDevices,
                      io);
    addResourceFolder(root, QStringLiteral("Other resources"), Category::SystemDevices, other);
}

} // namespace

QString viewModeName(ViewMode mode)
{
    switch (mode) {
    case ViewMode::ByType:       return QStringLiteral("Devices by type");
    case ViewMode::ByConnection: return QStringLiteral("Devices by connection");
    case ViewMode::ByBus:        return QStringLiteral("Devices by bus");
    case ViewMode::ByResource:   return QStringLiteral("Resources by type");
    }
    return {};
}

std::unique_ptr<TreeItem> build(const DeviceScanner::Snapshot &snapshot,
                                const SystemProfile &profile, const Options &options)
{
    auto root = makeRoot(profile);

    switch (options.mode) {
    case ViewMode::ByType:
        buildByType(root.get(), snapshot, options);
        break;
    case ViewMode::ByConnection:
        buildByConnection(root.get(), snapshot, options);
        break;
    case ViewMode::ByBus:
        buildByBus(root.get(), snapshot, options);
        break;
    case ViewMode::ByResource:
        buildByResource(root.get(), snapshot, options);
        break;
    }

    // The connection view must keep sysfs ordering inside a bus to stay
    // faithful to the topology; the other views read better sorted.
    // The problems-only filter lives in the proxy model, not here, so toggling
    // it does not force a rebuild.
    if (options.mode != ViewMode::ByResource)
        root->sortChildren(options.mode != ViewMode::ByConnection);

    return root;
}

} // namespace TreeBuilder
