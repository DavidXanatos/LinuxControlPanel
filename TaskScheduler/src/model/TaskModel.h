#pragma once

#include "core/Tasks.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>

class TaskModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { NameColumn, StatusColumn, TriggerColumn, NextColumn, LastColumn, ResultColumn, ActionColumn,
                  RunAsColumn, ColumnCount };
    enum Role { IdRole = Qt::UserRole, SortRole, LibraryRole };

    explicit TaskModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void setTasks(const QList<Task> &tasks);
    const QList<Task> &tasks() const { return m_tasks; }
    const Task *find(const QString &id) const;

private:
    QList<Task> m_tasks;
};

/// The library node's tasks ("" = all), and the search box.
class TaskFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit TaskFilterProxy(QObject *parent = nullptr);
    void setLibrary(const QString &prefix);
    void setSearchText(const QString &text);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_library, m_search;
};
