#include "model/TreeItem.h"

#include <algorithm>

TreeItem::TreeItem(Kind kind, QString label)
    : m_kind(kind), m_label(std::move(label))
{
}

TreeItem *TreeItem::addChild(std::unique_ptr<TreeItem> child)
{
    child->m_parent = this;
    m_children.push_back(std::move(child));
    m_countCache = -1;
    m_problemCache = -1;
    return m_children.back().get();
}

TreeItem *TreeItem::addFolder(const QString &label, Category category)
{
    auto item = std::make_unique<TreeItem>(Kind::Folder, label);
    item->m_category = category;
    return addChild(std::move(item));
}

TreeItem *TreeItem::addDevice(const DevicePtr &device, const QString &labelOverride)
{
    auto item = std::make_unique<TreeItem>(Kind::Device,
                                          labelOverride.isEmpty() ? device->displayName
                                                                  : labelOverride);
    item->m_device = device;
    item->m_category = device->category;
    return addChild(std::move(item));
}

TreeItem *TreeItem::childAt(int row) const
{
    if (row < 0 || row >= childCount())
        return nullptr;
    return m_children[static_cast<size_t>(row)].get();
}

int TreeItem::row() const
{
    if (!m_parent)
        return 0;
    const auto &siblings = m_parent->m_children;
    for (size_t i = 0; i < siblings.size(); ++i) {
        if (siblings[i].get() == this)
            return static_cast<int>(i);
    }
    return 0;
}

void TreeItem::sortChildren(bool recursive)
{
    std::stable_sort(m_children.begin(), m_children.end(),
                     [](const std::unique_ptr<TreeItem> &a, const std::unique_ptr<TreeItem> &b) {
                         // Folders first, then case-insensitive natural order.
                         const bool aFolder = a->kind() == Kind::Folder;
                         const bool bFolder = b->kind() == Kind::Folder;
                         if (aFolder != bFolder)
                             return aFolder;
                         const int cmp = a->m_label.localeAwareCompare(b->m_label);
                         if (cmp != 0)
                             return cmp < 0;
                         // Ties: keep sysfs order so 1-1 sorts before 1-10.
                         const QString ak = a->isDevice() ? a->m_device->sysPath : QString();
                         const QString bk = b->isDevice() ? b->m_device->sysPath : QString();
                         return ak < bk;
                     });

    if (!recursive)
        return;
    for (auto &child : m_children)
        child->sortChildren(true);
}

QString TreeItem::statusText() const
{
    if (!isDevice())
        return {};
    return deviceStatusName(m_device->status);
}

QString TreeItem::driverText() const
{
    if (!isDevice())
        return {};
    if (!m_device->hasDriver)
        return {};
    if (m_device->moduleName.isEmpty() || m_device->moduleName == m_device->driver)
        return m_device->driver;
    return QStringLiteral("%1 (%2)").arg(m_device->driver, m_device->moduleName);
}

QString TreeItem::locationText() const
{
    if (!isDevice())
        return {};
    if (!m_device->locationText.isEmpty())
        return m_device->locationText;
    return m_device->kernelName;
}

QString TreeItem::toolTipText() const
{
    if (m_kind == Kind::Folder) {
        const CategoryMeta &meta = categoryMeta(m_category);
        return QStringLiteral("<b>%1</b><br>%2<br><br>%3 device(s)")
            .arg(m_label.toHtmlEscaped(), meta.blurb.toHtmlEscaped())
            .arg(deviceCountBelow());
    }
    if (!isDevice())
        return m_label;

    const DeviceInfo &d = *m_device;
    QStringList rows;
    auto row = [&rows](const QString &k, const QString &v) {
        if (!v.isEmpty())
            rows << QStringLiteral("<tr><td style='padding-right:8px'><b>%1</b></td><td>%2</td></tr>")
                        .arg(k.toHtmlEscaped(), v.toHtmlEscaped());
    };
    row(QStringLiteral("Class"), d.classDescription);
    row(QStringLiteral("Bus"), busTypeName(d.bus));
    row(QStringLiteral("Location"), d.locationText);
    row(QStringLiteral("Driver"),
        d.hasDriver ? d.driver : QStringLiteral("(none bound)"));
    row(QStringLiteral("Module"), d.moduleName);
    row(QStringLiteral("Device nodes"), d.devNodes.join(QStringLiteral(", ")));
    row(QStringLiteral("sysfs"), d.sysPath);

    return QStringLiteral("<b>%1</b><table>%2</table>")
        .arg(d.displayName.toHtmlEscaped(), rows.join(QString()));
}

const QString &TreeItem::searchText() const
{
    if (!m_searchCache.isNull())
        return m_searchCache;

    QStringList parts;
    parts << m_label;
    if (isDevice()) {
        const DeviceInfo &d = *m_device;
        parts << d.displayName << d.vendorName << d.modelName << d.classDescription
              << d.subsystemName << d.kernelName << d.subsystem << d.driver << d.moduleName
              << d.modalias << d.hardwareId << d.sysPath << d.pciSlot << d.serial
              << d.locationText << d.devNodes.join(QLatin1Char(' '))
              << categoryTitle(d.category);
        if (d.pciVendorId || d.pciDeviceId) {
            parts << QStringLiteral("%1:%2")
                         .arg(d.pciVendorId, 4, 16, QLatin1Char('0'))
                         .arg(d.pciDeviceId, 4, 16, QLatin1Char('0'));
        }
        if (d.usbVendorId || d.usbProductId) {
            parts << QStringLiteral("%1:%2")
                         .arg(d.usbVendorId, 4, 16, QLatin1Char('0'))
                         .arg(d.usbProductId, 4, 16, QLatin1Char('0'));
        }
    } else {
        parts << categoryMeta(m_category).blurb;
    }

    parts.removeAll(QString());
    m_searchCache = parts.join(QLatin1Char(' ')).toLower();
    if (m_searchCache.isNull())
        m_searchCache = QStringLiteral("");
    return m_searchCache;
}

bool TreeItem::hasProblem() const
{
    return isDevice() && m_device->status == DeviceStatus::NoDriver;
}

bool TreeItem::subtreeHasProblem() const
{
    if (m_problemCache >= 0)
        return m_problemCache != 0;

    bool problem = hasProblem();
    if (!problem) {
        for (const auto &child : m_children) {
            if (child->subtreeHasProblem()) {
                problem = true;
                break;
            }
        }
    }
    m_problemCache = problem ? 1 : 0;
    return problem;
}

int TreeItem::deviceCountBelow() const
{
    if (m_countCache >= 0)
        return m_countCache;

    int count = isDevice() ? 1 : 0;
    for (const auto &child : m_children)
        count += child->deviceCountBelow();
    m_countCache = count;
    return count;
}

QString TreeItem::persistentKey() const
{
    switch (m_kind) {
    case Kind::Root:
        return QStringLiteral("root");
    case Kind::Folder:
        return categoryKey(m_category) + QLatin1Char('|') + m_label;
    case Kind::Device:
        return m_device ? m_device->sysPath : m_label;
    }
    return m_label;
}
