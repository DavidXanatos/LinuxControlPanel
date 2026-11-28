#include "model/TaskModel.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QStyle>

namespace {

QString when(const QDateTime &t)
{
    return t.isValid() ? t.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();
}

} // namespace

TaskModel::TaskModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int TaskModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_tasks.size());
}

int TaskModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant TaskModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_tasks.size())
        return {};
    const Task &t = m_tasks.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case SortRole:
        switch (index.column()) {
        case NameColumn:    return t.name;
        case StatusColumn:  return t.running ? QStringLiteral("Running") : t.enabled ? QStringLiteral("Ready") : QStringLiteral("Disabled");
        case TriggerColumn: return t.trigger;
        case NextColumn:    return role == SortRole ? QVariant(t.next) : QVariant(when(t.next));
        case LastColumn:    return role == SortRole ? QVariant(t.last) : QVariant(when(t.last));
        case ResultColumn:  return t.lastResult;
        case ActionColumn:  return t.command;
        case RunAsColumn:   return t.runAs;
        }
        break;
    case Qt::DecorationRole:
        if (index.column() == NameColumn) {
            if (t.running)
                return Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay);
            if (!t.enabled)
                return Lcp::themedIcon("media-playback-pause", QStyle::SP_MediaPause);
            switch (t.kind) {
            case Task::Kind::Timer:          return Lcp::themedIcon("chronometer", QStyle::SP_FileDialogDetailedView);
            case Task::Kind::CronEntry:      return Lcp::themedIcon("view-calendar-tasks", QStyle::SP_FileDialogListView);
            case Task::Kind::PeriodicScript: return Lcp::themedIcon("text-x-script", QStyle::SP_FileIcon);
            case Task::Kind::AnacronJob:     return Lcp::themedIcon("view-calendar-day", QStyle::SP_FileDialogInfoView);
            }
        }
        if (index.column() == ResultColumn && t.lastResult.startsWith(QLatin1String("Failed")))
            return Lcp::themedIcon("dialog-error", QStyle::SP_MessageBoxCritical);
        break;
    case Qt::ToolTipRole:
        if (index.column() == TriggerColumn)
            return t.schedule;
        if (index.column() == ActionColumn || index.column() == NameColumn)
            return t.description.isEmpty() ? t.command : t.description + u'\n' + t.command;
        break;
    case Qt::ForegroundRole:
        if (!t.enabled)
            return QApplication::palette().brush(QPalette::Disabled, QPalette::Text);
        break;
    case IdRole:
        return t.id;
    case LibraryRole:
        return t.library;
    }
    return {};
}

QVariant TaskModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case NameColumn:    return QStringLiteral("Name");
    case StatusColumn:  return QStringLiteral("Status");
    case TriggerColumn: return QStringLiteral("Triggers");
    case NextColumn:    return QStringLiteral("Next Run Time");
    case LastColumn:    return QStringLiteral("Last Run Time");
    case ResultColumn:  return QStringLiteral("Last Run Result");
    case ActionColumn:  return QStringLiteral("Action");
    case RunAsColumn:   return QStringLiteral("Runs As");
    }
    return {};
}

void TaskModel::setTasks(const QList<Task> &tasks)
{
    beginResetModel();
    m_tasks = tasks;
    endResetModel();
}

const Task *TaskModel::find(const QString &id) const
{
    for (const Task &t : m_tasks) {
        if (t.id == id)
            return &t;
    }
    return nullptr;
}

TaskFilterProxy::TaskFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(TaskModel::SortRole);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void TaskFilterProxy::setLibrary(const QString &prefix)
{
    m_library = prefix;
    invalidateFilter();
}

void TaskFilterProxy::setSearchText(const QString &text)
{
    m_search = text.trimmed();
    invalidateFilter();
}

bool TaskFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    const QString library = idx.data(TaskModel::LibraryRole).toString();
    // "periodic/" shows all four periods, "periodic/daily" one of them.
    if (!m_library.isEmpty() && library != m_library && !library.startsWith(m_library))
        return false;
    if (m_search.isEmpty())
        return true;
    for (int c = 0; c < sourceModel()->columnCount(); ++c) {
        if (sourceModel()->index(sourceRow, c, sourceParent).data().toString().contains(m_search, Qt::CaseInsensitive))
            return true;
    }
    return false;
}
