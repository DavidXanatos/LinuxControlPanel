#pragma once

#include "core/DeviceInfo.h"

#include <QString>
#include <memory>
#include <vector>

// One row in the tree. A tree is built per view arrangement, while the
// DeviceInfo records are shared, so the same device can appear in several
// arrangements (or several times within one) without being copied.
class TreeItem
{
public:
    enum class Kind {
        Root,   // the machine
        Folder, // a category / bus / resource-kind grouping
        Device, // a real device
    };

    explicit TreeItem(Kind kind, QString label = {});

    // --- structure ------------------------------------------------------
    TreeItem *addChild(std::unique_ptr<TreeItem> child);
    TreeItem *addFolder(const QString &label, Category category);
    TreeItem *addDevice(const DevicePtr &device, const QString &labelOverride = {});

    TreeItem *parent() const { return m_parent; }
    int childCount() const { return static_cast<int>(m_children.size()); }
    TreeItem *childAt(int row) const;
    int row() const;

    // Sorts children by label; folders always precede devices.
    void sortChildren(bool recursive = true);

    // --- content --------------------------------------------------------
    Kind kind() const { return m_kind; }
    const QString &label() const { return m_label; }
    void setLabel(const QString &label) { m_label = label; }

    Category category() const { return m_category; }
    void setCategory(Category c) { m_category = c; }

    const DevicePtr &device() const { return m_device; }
    bool isDevice() const { return m_kind == Kind::Device && m_device != nullptr; }

    // Secondary text shown in the Status/Driver/Location columns.
    QString statusText() const;
    QString driverText() const;
    QString locationText() const;
    QString toolTipText() const;

    // Lowercased haystack used by the search box.
    const QString &searchText() const;

    // True when this row or any descendant needs attention.
    bool hasProblem() const;
    bool subtreeHasProblem() const;

    // Number of devices in this subtree (folders show it in their caption).
    int deviceCountBelow() const;

    // Stable key for saving expansion/selection state.
    QString persistentKey() const;

private:
    Kind m_kind;
    QString m_label;
    Category m_category = Category::Unknown;
    DevicePtr m_device;
    TreeItem *m_parent = nullptr;
    std::vector<std::unique_ptr<TreeItem>> m_children;

    mutable QString m_searchCache;
    mutable int m_countCache = -1;
    mutable int m_problemCache = -1;
};
