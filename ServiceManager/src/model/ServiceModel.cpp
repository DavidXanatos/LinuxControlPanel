#include "model/ServiceModel.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyle>

namespace {
} // namespace

ServiceModel::ServiceModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int ServiceModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_services.size());
}

int ServiceModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QIcon ServiceModel::statusIcon(Service::Status status)
{
    switch (status) {
    case Service::Status::Running:
        return Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay);
    case Service::Status::Exited:
        return Lcp::themedIcon("dialog-ok-apply", QStyle::SP_DialogApplyButton);
    case Service::Status::Failed:
        return Lcp::themedIcon("dialog-error", QStyle::SP_MessageBoxCritical);
    case Service::Status::Starting:
    case Service::Status::Stopping:
    case Service::Status::Reloading:
        return Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload);
    case Service::Status::Stopped:
    case Service::Status::Unknown:
        break;
    }
    return Lcp::themedIcon("media-playback-stop", QStyle::SP_MediaStop);
}

QVariant ServiceModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_services.size())
        return {};
    const Service &s = m_services.at(index.row());

    switch (role) {
    case Qt::DisplayRole:
    case SortRole:
        switch (index.column()) {
        case NameColumn:        return s.shortName();
        case DescriptionColumn: return s.description;
        case StatusColumn:      return role == SortRole ? QVariant(int(s.status())) : QVariant(Service::statusName(s.status()));
        case StartupColumn:     return role == SortRole ? QVariant(int(s.startupType())) : QVariant(Service::startupTypeName(s.startupType()));
        case StateColumn:       return QStringLiteral("%1 · %2").arg(s.load, s.sub);
        }
        break;
    case Qt::DecorationRole:
        if (index.column() == NameColumn)
            return statusIcon(s.status());
        break;
    case Qt::ToolTipRole:
        switch (index.column()) {
        case NameColumn:    return s.name;
        case StartupColumn: return Service::startupTypeExplanation(s.startupType())
                                + (s.preset.isEmpty() ? QString() : QStringLiteral("\nVendor preset: %1").arg(s.preset));
        case StateColumn:   return QStringLiteral("load: %1, active: %2, sub: %3, unit file: %4")
                                .arg(s.load, s.active, s.sub, s.fileState.isEmpty() ? QStringLiteral("none") : s.fileState);
        case DescriptionColumn: return s.description;
        }
        break;
    case Qt::FontRole:
        if (s.status() == Service::Status::Failed) {
            QFont f;
            f.setBold(true);
            return f;
        }
        break;
    case Qt::ForegroundRole:
        if (s.startupType() == Service::StartupType::Disabled)
            return QApplication::palette().brush(QPalette::Disabled, QPalette::Text);
        break;
    case ServiceNameRole:
        return s.name;
    }
    return {};
}

QVariant ServiceModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case NameColumn:        return QStringLiteral("Name");
    case DescriptionColumn: return QStringLiteral("Description");
    case StatusColumn:      return QStringLiteral("Status");
    case StartupColumn:     return QStringLiteral("Startup Type");
    case StateColumn:       return QStringLiteral("State");
    }
    return {};
}

void ServiceModel::setServices(const Services &services)
{
    // The same services in the same order: update in place.
    bool sameSet = services.size() == m_services.size();
    for (qsizetype i = 0; sameSet && i < services.size(); ++i)
        sameSet = services.at(i).name == m_services.at(i).name;
    if (!sameSet) {
        beginResetModel();
        m_services = services;
        endResetModel();
        return;
    }
    for (qsizetype i = 0; i < services.size(); ++i) {
        const Service &a = m_services.at(i);
        const Service &b = services.at(i);
        if (a.active == b.active && a.sub == b.sub && a.load == b.load && a.fileState == b.fileState
            && a.description == b.description && a.preset == b.preset)
            continue;
        m_services[i] = b;
        emit dataChanged(index(int(i), 0), index(int(i), ColumnCount - 1));
    }
}

const Service *ServiceModel::find(const QString &name) const
{
    const int row = rowOf(name);
    return row < 0 ? nullptr : &m_services.at(row);
}

int ServiceModel::rowOf(const QString &name) const
{
    for (qsizetype i = 0; i < m_services.size(); ++i) {
        if (m_services.at(i).name == name)
            return int(i);
    }
    return -1;
}

// ------------------------------------------------------------------ proxy

ServiceFilterProxy::ServiceFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(ServiceModel::SortRole);
    setSortCaseSensitivity(Qt::CaseInsensitive);
    setDynamicSortFilter(true);
}

void ServiceFilterProxy::setShow(Show show)
{
    m_show = show;
    invalidateFilter(); // Qt 6.5+ (beginFilterChange() is 6.9)
}

void ServiceFilterProxy::setSearchText(const QString &text)
{
    m_search = text.trimmed();
    invalidateFilter();
}

bool ServiceFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &) const
{
    auto *model = static_cast<ServiceModel *>(sourceModel());
    const Service &s = model->services().at(sourceRow);
    switch (m_show) {
    case Show::All:
        break;
    case Show::Running:
        if (!s.isRunning())
            return false;
        break;
    case Show::Stopped:
        if (s.isRunning() || s.status() == Service::Status::Failed)
            return false;
        break;
    case Show::Failed:
        if (s.status() != Service::Status::Failed)
            return false;
        break;
    case Show::Automatic:
        if (s.startupType() != Service::StartupType::Automatic)
            return false;
        break;
    case Show::Disabled:
        if (s.startupType() != Service::StartupType::Disabled)
            return false;
        break;
    }
    if (m_search.isEmpty())
        return true;
    return s.name.contains(m_search, Qt::CaseInsensitive) || s.description.contains(m_search, Qt::CaseInsensitive);
}
