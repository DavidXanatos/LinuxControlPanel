#include "model/AccountModels.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QStyle>

namespace {
} // namespace

// ------------------------------------------------------------------ users

UserModel::UserModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int UserModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_users.size());
}

int UserModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant UserModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_users.size())
        return {};
    const Accounts::User &u = m_users.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case SortRole:
        switch (index.column()) {
        case NameColumn:     return u.name;
        case FullNameColumn: return u.fullName;
        case UidColumn:      return role == SortRole ? QVariant(u.uid) : QVariant(QString::number(u.uid));
        case GroupColumn:    return u.primaryGroup;
        case GroupsColumn:   return u.groups.join(QStringLiteral(", "));
        case HomeColumn:     return u.home;
        case ShellColumn:    return u.shell;
        case StatusColumn:   return u.statusText();
        case LastLoginColumn:
            if (role == SortRole)
                return u.lastLogin;
            if (u.loggedIn)
                return QStringLiteral("logged in now");
            return u.lastLogin.isValid() ? u.lastLogin.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();
        }
        break;
    case Qt::DecorationRole:
        if (index.column() == NameColumn) {
            if (u.uid == 0)
                return Lcp::themedIcon("user-identity", QStyle::SP_ComputerIcon);
            if (u.shadowKnown && (u.password == Accounts::User::Password::Locked || u.isExpired()))
                return Lcp::themedIcon("object-locked", QStyle::SP_MessageBoxWarning);
            return u.system ? Lcp::themedIcon("applications-system", QStyle::SP_DriveHDIcon)
                            : Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon);
        }
        break;
    case Qt::ToolTipRole:
        if (index.column() == GroupsColumn)
            return u.groups.join(u'\n');
        if (index.column() == StatusColumn && !u.shadowKnown)
            return QStringLiteral("The password state is in /etc/shadow, which only root can read.");
        break;
    case Qt::ForegroundRole:
        if (u.system && u.uid != 0) // a service account
            return QApplication::palette().brush(QPalette::Disabled, QPalette::Text);
        break;
    case NameRole:
        return u.name;
    case HiddenRole:
        return u.system && u.uid != 0;
    }
    return {};
}

QVariant UserModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case NameColumn:      return QStringLiteral("Name");
    case FullNameColumn:  return QStringLiteral("Full Name");
    case UidColumn:       return QStringLiteral("UID");
    case GroupColumn:     return QStringLiteral("Primary Group");
    case GroupsColumn:    return QStringLiteral("Member Of");
    case HomeColumn:      return QStringLiteral("Home");
    case ShellColumn:     return QStringLiteral("Shell");
    case StatusColumn:    return QStringLiteral("Status");
    case LastLoginColumn: return QStringLiteral("Last Login");
    }
    return {};
}

void UserModel::setUsers(const QList<Accounts::User> &users)
{
    beginResetModel();
    m_users = users;
    endResetModel();
}

const Accounts::User *UserModel::find(const QString &name) const
{
    for (const Accounts::User &u : m_users) {
        if (u.name == name)
            return &u;
    }
    return nullptr;
}

// ----------------------------------------------------------------- groups

GroupModel::GroupModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int GroupModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_groups.size());
}

int GroupModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant GroupModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_groups.size())
        return {};
    const Accounts::Group &g = m_groups.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case SortRole:
        switch (index.column()) {
        case NameColumn:    return g.name;
        case GidColumn:     return role == SortRole ? QVariant(g.gid) : QVariant(QString::number(g.gid));
        case MembersColumn: return g.members.join(QStringLiteral(", "));
        case PrimaryColumn: return g.primaryOf.join(QStringLiteral(", "));
        }
        break;
    case Qt::DecorationRole:
        if (index.column() == NameColumn)
            return Lcp::themedIcon("system-users", QStyle::SP_DirIcon);
        break;
    case Qt::ToolTipRole:
        if (index.column() == NameColumn)
            return g.system ? QStringLiteral("A system group (GID below GID_MIN)") : QStringLiteral("A user group");
        break;
    case NameRole:
        return g.name;
    case HiddenRole:
        return false;
    }
    return {};
}

QVariant GroupModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case NameColumn:    return QStringLiteral("Name");
    case GidColumn:     return QStringLiteral("GID");
    case MembersColumn: return QStringLiteral("Members");
    case PrimaryColumn: return QStringLiteral("Primary Group Of");
    }
    return {};
}

void GroupModel::setGroups(const QList<Accounts::Group> &groups)
{
    beginResetModel();
    m_groups = groups;
    endResetModel();
}

const Accounts::Group *GroupModel::find(const QString &name) const
{
    for (const Accounts::Group &g : m_groups) {
        if (g.name == name)
            return &g;
    }
    return nullptr;
}

// ------------------------------------------------------------------ proxy

AccountFilterProxy::AccountFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(UserModel::SortRole); // same value in both models
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void AccountFilterProxy::setShowSystem(bool show)
{
    m_showSystem = show;
    invalidateFilter();
}

void AccountFilterProxy::setSearchText(const QString &text)
{
    m_search = text.trimmed();
    invalidateFilter();
}

bool AccountFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!m_showSystem && idx.data(UserModel::HiddenRole).toBool())
        return false;
    if (m_search.isEmpty())
        return true;
    for (int c = 0; c < sourceModel()->columnCount(); ++c) {
        if (sourceModel()->index(sourceRow, c, sourceParent).data().toString().contains(m_search, Qt::CaseInsensitive))
            return true;
    }
    return false;
}
