#include "model/DeviceFilterProxy.h"

#include "model/DeviceTreeModel.h"

namespace {
constexpr int kMaxDescendantDepth = 32;
}

DeviceFilterProxy::DeviceFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
}

void DeviceFilterProxy::refilter()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

void DeviceFilterProxy::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_search)
        return;
    m_search = trimmed;
    // Space-separated terms are ANDed, which makes "intel audio" behave the way
    // people expect.
    m_terms = trimmed.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    refilter();
}

void DeviceFilterProxy::setProblemsOnly(bool enabled)
{
    if (m_problemsOnly == enabled)
        return;
    m_problemsOnly = enabled;
    refilter();
}

bool DeviceFilterProxy::matchesSelf(const QModelIndex &index) const
{
    if (m_problemsOnly && !index.data(DeviceTreeModel::SubtreeProblemRole).toBool())
        return false;
    if (m_terms.isEmpty())
        return true;

    const QString haystack = index.data(DeviceTreeModel::SearchRole).toString();
    for (const QString &term : m_terms) {
        if (!haystack.contains(term))
            return false;
    }
    return true;
}

bool DeviceFilterProxy::matchesDescendant(const QModelIndex &index, int depth) const
{
    if (depth > kMaxDescendantDepth)
        return false;

    const QAbstractItemModel *model = sourceModel();
    const int rows = model->rowCount(index);
    for (int row = 0; row < rows; ++row) {
        const QModelIndex child = model->index(row, 0, index);
        if (matchesSelf(child))
            return true;
        if (matchesDescendant(child, depth + 1))
            return true;
    }
    return false;
}

bool DeviceFilterProxy::matchesAncestor(const QModelIndex &parent) const
{
    // Only the text search propagates downwards; "problems only" must stay
    // strict or every child of a flagged device would reappear.
    if (m_terms.isEmpty())
        return false;

    for (QModelIndex a = parent; a.isValid(); a = a.parent()) {
        const QString haystack = a.data(DeviceTreeModel::SearchRole).toString();
        bool all = true;
        for (const QString &term : m_terms) {
            if (!haystack.contains(term)) {
                all = false;
                break;
            }
        }
        if (all)
            return true;
    }
    return false;
}

bool DeviceFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (!isFiltering())
        return true;

    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!index.isValid())
        return false;

    if (matchesSelf(index))
        return true;

    // Keep a row whose subtree contains a hit, so the user can see the path.
    if (matchesDescendant(index))
        return true;

    // Keep the contents of a folder whose own name matched.
    if (matchesAncestor(sourceParent)) {
        if (!m_problemsOnly)
            return true;
        return index.data(DeviceTreeModel::SubtreeProblemRole).toBool();
    }

    return false;
}
