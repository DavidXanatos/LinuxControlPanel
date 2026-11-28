#pragma once

#include "core/Service.h"

#include <QAbstractTableModel>
#include <QIcon>
#include <QSortFilterProxyModel>

//
// The services, one row each. A refresh with the same set of services only
// updates the rows that changed, so the selection and the scroll position
// survive the periodic refresh; a different set resets the model.
//
class ServiceModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { NameColumn, DescriptionColumn, StatusColumn, StartupColumn, StateColumn, ColumnCount };
    enum Role { ServiceNameRole = Qt::UserRole, SortRole };

    explicit ServiceModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void setServices(const Services &services);
    const Services &services() const { return m_services; }
    const Service *find(const QString &name) const;
    int rowOf(const QString &name) const;

    static QIcon statusIcon(Service::Status status);

private:
    Services m_services;
};

/// What the list shows: a status filter and the search box.
class ServiceFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    enum class Show { All, Running, Stopped, Failed, Automatic, Disabled };

    explicit ServiceFilterProxy(QObject *parent = nullptr);

    void setShow(Show show);
    void setSearchText(const QString &text);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    Show m_show = Show::All;
    QString m_search;
};
