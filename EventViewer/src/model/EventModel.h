#pragma once

#include "core/JournalEntry.h"

#include <QAbstractTableModel>
#include <QIcon>
#include <QSet>

//
// The events of the current view, newest first: a page at a time appended at
// the bottom as the user scrolls (older), entries from --follow inserted at
// the top (newer). Capped, so a live view of a chatty system cannot grow
// without bound -- the oldest drop off the bottom.
//
class EventModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { LevelColumn, TimeColumn, SourceColumn, PidColumn, UnitColumn, MessageColumn, ColumnCount };
    static constexpr int kMaxEntries = 200000;

    explicit EventModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void clear();
    void appendOlder(const JournalEntries &entries);   // newest-first page
    void prependNewer(const JournalEntries &entries);  // oldest-first, as followed

    const JournalEntry &entry(int row) const { return m_entries.at(row); }
    const JournalEntries &entries() const { return m_entries; }
    /// The oldest entry's cursor, where the next older page starts.
    QString oldestCursor() const;

    static QIcon levelIcon(JournalEntry::Level level);

private:
    JournalEntries m_entries;
    QSet<QString> m_cursors; // what is already here: a page and the follower may overlap
};
