#include "model/EventModel.h"

#include <QApplication>
#include <QBrush>
#include <QFont>
#include <QPalette>
#include <QStyle>

EventModel::EventModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int EventModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

int EventModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QIcon EventModel::levelIcon(JournalEntry::Level level)
{
    // The desktop theme's dialog icons, as Event Viewer uses the system's;
    // the style's own where the theme has none.
    QStyle *style = QApplication::style();
    switch (level) {
    case JournalEntry::Level::Critical:
        return QIcon::fromTheme(QStringLiteral("dialog-error"),
                                style->standardIcon(QStyle::SP_MessageBoxCritical));
    case JournalEntry::Level::Error:
        return QIcon::fromTheme(QStringLiteral("data-error"),
                                QIcon::fromTheme(QStringLiteral("dialog-error"),
                                                 style->standardIcon(QStyle::SP_MessageBoxCritical)));
    case JournalEntry::Level::Warning:
        return QIcon::fromTheme(QStringLiteral("dialog-warning"),
                                style->standardIcon(QStyle::SP_MessageBoxWarning));
    case JournalEntry::Level::Information:
        return QIcon::fromTheme(QStringLiteral("dialog-information"),
                                style->standardIcon(QStyle::SP_MessageBoxInformation));
    case JournalEntry::Level::Verbose:
        return QIcon::fromTheme(QStringLiteral("documentinfo"),
                                QIcon::fromTheme(QStringLiteral("dialog-information"),
                                                 style->standardIcon(QStyle::SP_FileDialogInfoView)));
    }
    return QIcon();
}

QVariant EventModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    const JournalEntry &e = m_entries.at(index.row());

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case LevelColumn:   return JournalEntry::levelName(e.level());
        case TimeColumn:    return e.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        case SourceColumn:  return e.source;
        case PidColumn:     return e.pid;
        case UnitColumn:    return e.unit;
        case MessageColumn: return e.summary();
        }
    }
    if (role == Qt::DecorationRole && index.column() == LevelColumn)
        return levelIcon(e.level());
    if (role == Qt::ToolTipRole && index.column() == MessageColumn)
        return e.message.size() > 2000 ? e.message.left(2000) + QStringLiteral(" …") : e.message;
    if (role == Qt::ToolTipRole && index.column() == LevelColumn)
        return QStringLiteral("%1 (priority %2, %3)")
            .arg(JournalEntry::levelName(e.level()))
            .arg(e.priority)
            .arg(JournalEntry::priorityName(e.priority));
    if (role == Qt::FontRole && e.level() <= JournalEntry::Level::Error) {
        QFont f;
        f.setBold(e.level() == JournalEntry::Level::Critical);
        return f;
    }
    if (role == Qt::ForegroundRole && e.level() == JournalEntry::Level::Verbose)
        return QApplication::palette().brush(QPalette::Disabled, QPalette::Text);
    return {};
}

QVariant EventModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case LevelColumn:   return QStringLiteral("Level");
    case TimeColumn:    return QStringLiteral("Date and Time");
    case SourceColumn:  return QStringLiteral("Source");
    case PidColumn:     return QStringLiteral("PID");
    case UnitColumn:    return QStringLiteral("Unit");
    case MessageColumn: return QStringLiteral("Message");
    }
    return {};
}

void EventModel::clear()
{
    beginResetModel();
    m_entries.clear();
    m_cursors.clear();
    endResetModel();
}

void EventModel::appendOlder(const JournalEntries &entries)
{
    JournalEntries fresh;
    for (const JournalEntry &e : entries) {
        if (!m_cursors.contains(e.cursor))
            fresh << e;
    }
    if (fresh.isEmpty())
        return;
    // At the cap, older entries are not added: the newest stay.
    const qsizetype room = kMaxEntries - m_entries.size();
    if (room <= 0)
        return;
    if (fresh.size() > room)
        fresh.resize(room);
    beginInsertRows(QModelIndex(), int(m_entries.size()), int(m_entries.size() + fresh.size() - 1));
    for (const JournalEntry &e : fresh) {
        m_cursors.insert(e.cursor);
        m_entries.append(e);
    }
    endInsertRows();
}

void EventModel::prependNewer(const JournalEntries &entries)
{
    JournalEntries fresh;
    // Followed entries arrive oldest first; the table is newest first.
    for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
        if (!m_cursors.contains(it->cursor))
            fresh << *it;
    }
    if (fresh.isEmpty())
        return;
    beginInsertRows(QModelIndex(), 0, int(fresh.size() - 1));
    for (qsizetype i = fresh.size() - 1; i >= 0; --i) {
        m_cursors.insert(fresh.at(i).cursor);
        m_entries.prepend(fresh.at(i));
    }
    endInsertRows();
    // Over the cap: the oldest go.
    if (m_entries.size() > kMaxEntries) {
        const int first = kMaxEntries;
        const int last = int(m_entries.size() - 1);
        beginRemoveRows(QModelIndex(), first, last);
        for (int i = last; i >= first; --i)
            m_cursors.remove(m_entries.at(i).cursor);
        m_entries.resize(kMaxEntries);
        endRemoveRows();
    }
}

QString EventModel::oldestCursor() const
{
    return m_entries.isEmpty() ? QString() : m_entries.constLast().cursor;
}
