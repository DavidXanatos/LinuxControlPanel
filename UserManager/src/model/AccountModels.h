#pragma once

#include "core/Accounts.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>

class UserModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { NameColumn, FullNameColumn, UidColumn, GroupColumn, GroupsColumn, HomeColumn, ShellColumn,
                  StatusColumn, LastLoginColumn, ColumnCount };
    // HiddenRole: a service account (a daemon's: www-data, messagebus, ...),
    // shown only with "Service accounts" -- root is not one, it is the
    // machine's administrator and always listed, as Windows lists its own.
    enum Role { NameRole = Qt::UserRole, SortRole, HiddenRole };

    explicit UserModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void setUsers(const QList<Accounts::User> &users);
    const QList<Accounts::User> &users() const { return m_users; }
    const Accounts::User *find(const QString &name) const;

private:
    QList<Accounts::User> m_users;
};

class GroupModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { NameColumn, GidColumn, MembersColumn, PrimaryColumn, ColumnCount };
    // Groups are never hidden: sudo, audio, video, ... are what one manages.
    enum Role { NameRole = Qt::UserRole, SortRole, HiddenRole };

    explicit GroupModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void setGroups(const QList<Accounts::Group> &groups);
    const QList<Accounts::Group> &groups() const { return m_groups; }
    const Accounts::Group *find(const QString &name) const;

private:
    QList<Accounts::Group> m_groups;
};

/// Hides service accounts unless asked, and matches the search box.
class AccountFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit AccountFilterProxy(QObject *parent = nullptr);
    void setShowSystem(bool show);
    void setSearchText(const QString &text);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    bool m_showSystem = false;
    QString m_search;
};
