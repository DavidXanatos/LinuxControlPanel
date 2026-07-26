#pragma once

#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>

// Search + "problems only" filtering over DeviceTreeModel.
//
// A row is kept when it matches itself, when an ancestor matched (so the
// children of a matching category stay visible), or when a descendant matched
// (so the path to a hit is not hidden).
class DeviceFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit DeviceFilterProxy(QObject *parent = nullptr);

    void setSearchText(const QString &text);
    QString searchText() const { return m_search; }

    void setProblemsOnly(bool enabled);
    bool problemsOnly() const { return m_problemsOnly; }

    bool isFiltering() const { return !m_terms.isEmpty() || m_problemsOnly; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    // Qt 6.13 deprecates invalidateFilter() in favour of begin/endFilterChange();
    // this keeps the class buildable against both.
    void refilter();

    bool matchesSelf(const QModelIndex &index) const;
    bool matchesDescendant(const QModelIndex &index, int depth = 0) const;
    bool matchesAncestor(const QModelIndex &parent) const;

    QString m_search;
    QStringList m_terms; // all terms must match (AND), lowercased
    bool m_problemsOnly = false;
};
