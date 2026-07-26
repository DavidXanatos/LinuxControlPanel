#pragma once

#include "core/DeviceInfo.h"

#include <QVector>
#include <QWidget>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

// A grouped, filterable, copyable key/value view. Used by every property page
// so that all of them behave identically: type to narrow, Ctrl+C to copy the
// selection, right-click to copy a single value.
class PropertyTable : public QWidget
{
    Q_OBJECT

public:
    explicit PropertyTable(QWidget *parent = nullptr);

    void setGroups(const QVector<PropertyGroup> &groups);
    void clear();

    // Hides the built-in filter box when the caller provides its own.
    void setFilterVisible(bool visible);
    void setFilterPlaceholder(const QString &text);

    // Whole contents as tab-separated text, for the report/clipboard.
    QString toPlainText() const;

private slots:
    void applyFilter(const QString &text);
    void copySelection();
    void showContextMenu(const QPoint &pos);

private:
    void expandAllGroups();

    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QVector<PropertyGroup> m_groups;
};
