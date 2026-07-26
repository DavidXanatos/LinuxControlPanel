#pragma once

#include "core/DeviceInfo.h"
#include "model/TreeItem.h"

#include <QAbstractItemModel>
#include <QIcon>
#include <memory>

Q_DECLARE_METATYPE(DevicePtr)

class IconProvider;

// Adapts a TreeItem hierarchy to Qt's item views. The model does not own the
// device records, only the arrangement, so swapping the view mode is a cheap
// tree rebuild rather than a rescan.
class DeviceTreeModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    enum Column {
        DeviceColumn = 0,
        StatusColumn,
        DriverColumn,
        LocationColumn,
        ColumnCount,
    };

    enum Roles {
        DeviceRole = Qt::UserRole + 1, // DevicePtr
        SearchRole,                    // lowercased haystack
        IsFolderRole,                  // bool
        HasProblemRole,                // bool: this row
        SubtreeProblemRole,            // bool: this row or below
        PersistentKeyRole,             // QString
        SysPathRole,                   // QString
    };

    explicit DeviceTreeModel(IconProvider *icons, QObject *parent = nullptr);
    ~DeviceTreeModel() override;

    // Takes ownership of the new arrangement and resets the view.
    void setRoot(std::unique_ptr<TreeItem> root);
    TreeItem *rootItem() const { return m_root.get(); }

    TreeItem *itemAt(const QModelIndex &index) const;
    // Depth-first search for the row whose persistent key matches.
    QModelIndex indexForKey(const QString &key) const;

    // --- QAbstractItemModel ---------------------------------------------
    QModelIndex index(int row, int column,
                      const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

private:
    QModelIndex indexForItem(TreeItem *item, int column = 0) const;
    QIcon iconFor(const TreeItem *item) const;

    std::unique_ptr<TreeItem> m_root;
    IconProvider *m_icons;
};
