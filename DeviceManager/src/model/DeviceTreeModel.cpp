#include "model/DeviceTreeModel.h"

#include "ui/IconProvider.h"

#include <QApplication>
#include <QBrush>
#include <QFont>
#include <QPalette>

DeviceTreeModel::DeviceTreeModel(IconProvider *icons, QObject *parent)
    : QAbstractItemModel(parent), m_icons(icons)
{
}

DeviceTreeModel::~DeviceTreeModel() = default;

void DeviceTreeModel::setRoot(std::unique_ptr<TreeItem> root)
{
    beginResetModel();
    m_root = std::move(root);
    endResetModel();
}

TreeItem *DeviceTreeModel::itemAt(const QModelIndex &index) const
{
    if (!index.isValid())
        return m_root.get();
    return static_cast<TreeItem *>(index.internalPointer());
}

QModelIndex DeviceTreeModel::indexForItem(TreeItem *item, int column) const
{
    if (!item || item == m_root.get())
        return {};
    return createIndex(item->row(), column, item);
}

QModelIndex DeviceTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    if (!m_root || column < 0 || column >= ColumnCount)
        return {};

    TreeItem *parentItem = itemAt(parent);
    if (!parentItem)
        return {};
    TreeItem *child = parentItem->childAt(row);
    if (!child)
        return {};
    return createIndex(row, column, child);
}

QModelIndex DeviceTreeModel::parent(const QModelIndex &child) const
{
    if (!child.isValid())
        return {};
    TreeItem *item = static_cast<TreeItem *>(child.internalPointer());
    if (!item)
        return {};
    return indexForItem(item->parent());
}

int DeviceTreeModel::rowCount(const QModelIndex &parent) const
{
    if (!m_root)
        return 0;
    if (parent.isValid() && parent.column() != 0)
        return 0;
    TreeItem *item = itemAt(parent);
    return item ? item->childCount() : 0;
}

int DeviceTreeModel::columnCount(const QModelIndex &) const
{
    return ColumnCount;
}

QIcon DeviceTreeModel::iconFor(const TreeItem *item) const
{
    if (!m_icons)
        return {};
    switch (item->kind()) {
    case TreeItem::Kind::Root:
        return m_icons->categoryIcon(Category::Computer);
    case TreeItem::Kind::Folder:
        return m_icons->categoryIcon(item->category());
    case TreeItem::Kind::Device:
        return m_icons->deviceIcon(item->category(),
                                   item->hasProblem() ? IconProvider::Overlay::Warning
                                                      : IconProvider::Overlay::None);
    }
    return {};
}

QVariant DeviceTreeModel::data(const QModelIndex &index, int role) const
{
    TreeItem *item = itemAt(index);
    if (!item || item == m_root.get())
        return {};

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case DeviceColumn:
            if (item->kind() == TreeItem::Kind::Folder)
                return QStringLiteral("%1  (%2)").arg(item->label())
                    .arg(item->deviceCountBelow());
            return item->label();
        case StatusColumn:
            return item->statusText();
        case DriverColumn:
            return item->driverText();
        case LocationColumn:
            return item->locationText();
        default:
            return {};
        }

    case Qt::DecorationRole:
        return index.column() == DeviceColumn ? iconFor(item) : QVariant();

    case Qt::ToolTipRole:
        return item->toolTipText();

    case Qt::FontRole:
        if (item->kind() == TreeItem::Kind::Folder && index.column() == DeviceColumn) {
            QFont f;
            f.setBold(true);
            return f;
        }
        return {};

    case Qt::ForegroundRole:
        if (item->hasProblem())
            return QBrush(QColor(0xc0, 0x62, 0x00));
        if (item->isDevice() && item->device()->status == DeviceStatus::Informational
            && index.column() == DeviceColumn) {
            return QBrush(QApplication::palette().color(QPalette::Disabled, QPalette::Text));
        }
        return {};

    case DeviceRole:
        return item->isDevice() ? QVariant::fromValue(item->device()) : QVariant();
    case SearchRole:
        return item->searchText();
    case IsFolderRole:
        return item->kind() == TreeItem::Kind::Folder;
    case HasProblemRole:
        return item->hasProblem();
    case SubtreeProblemRole:
        return item->subtreeHasProblem();
    case PersistentKeyRole:
        return item->persistentKey();
    case SysPathRole:
        return item->isDevice() ? item->device()->sysPath : QString();

    default:
        return {};
    }
}

QVariant DeviceTreeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QAbstractItemModel::headerData(section, orientation, role);

    switch (section) {
    case DeviceColumn:   return QStringLiteral("Device");
    case StatusColumn:   return QStringLiteral("Status");
    case DriverColumn:   return QStringLiteral("Driver");
    case LocationColumn: return QStringLiteral("Location");
    default:             return {};
    }
}

Qt::ItemFlags DeviceTreeModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QModelIndex DeviceTreeModel::indexForKey(const QString &key) const
{
    if (!m_root || key.isEmpty())
        return {};

    // Iterative depth-first search; the tree is at most a few thousand rows.
    QVector<TreeItem *> stack;
    for (int i = m_root->childCount() - 1; i >= 0; --i)
        stack.append(m_root->childAt(i));

    while (!stack.isEmpty()) {
        TreeItem *item = stack.takeLast();
        if (item->persistentKey() == key)
            return indexForItem(item);
        for (int i = item->childCount() - 1; i >= 0; --i)
            stack.append(item->childAt(i));
    }
    return {};
}
