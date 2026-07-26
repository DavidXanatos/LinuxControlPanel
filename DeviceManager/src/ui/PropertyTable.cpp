#include "ui/PropertyTable.h"

#include <QApplication>
#include <QClipboard>
#include <QFont>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
constexpr int kGroupRole = Qt::UserRole + 1;
}

PropertyTable::PropertyTable(QWidget *parent)
    : QWidget(parent), m_filter(new QLineEdit(this)), m_tree(new QTreeWidget(this))
{
    m_filter->setClearButtonEnabled(true);
    m_filter->setPlaceholderText(QStringLiteral("Filter properties…"));

    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({QStringLiteral("Property"), QStringLiteral("Value")});
    m_tree->setAlternatingRowColors(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->header()->resizeSection(0, 260);
    // Values are frequently hex, paths or bitmasks; a fixed pitch helps.
    m_tree->setWordWrap(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(m_filter);
    layout->addWidget(m_tree, 1);

    connect(m_filter, &QLineEdit::textChanged, this, &PropertyTable::applyFilter);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this,
            &PropertyTable::showContextMenu);

    auto *copy = new QShortcut(QKeySequence::Copy, m_tree);
    copy->setContext(Qt::WidgetShortcut);
    connect(copy, &QShortcut::activated, this, &PropertyTable::copySelection);
}

void PropertyTable::setFilterVisible(bool visible)
{
    m_filter->setVisible(visible);
}

void PropertyTable::setFilterPlaceholder(const QString &text)
{
    m_filter->setPlaceholderText(text);
}

void PropertyTable::clear()
{
    m_groups.clear();
    m_tree->clear();
}

void PropertyTable::setGroups(const QVector<PropertyGroup> &groups)
{
    m_groups = groups;
    m_tree->clear();

    QFont groupFont = m_tree->font();
    groupFont.setBold(true);

    QFont valueFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);

    for (const PropertyGroup &group : groups) {
        if (group.isEmpty())
            continue;

        auto *header = new QTreeWidgetItem(m_tree);
        header->setText(0, group.title);
        header->setFirstColumnSpanned(true);
        header->setFont(0, groupFont);
        header->setData(0, kGroupRole, true);
        header->setFlags(Qt::ItemIsEnabled);
        // A subtle band separates groups without needing a custom delegate.
        const QColor band = palette().color(QPalette::AlternateBase).darker(108);
        header->setBackground(0, band);
        header->setBackground(1, band);

        for (const PropertyItem &item : group.items) {
            auto *row = new QTreeWidgetItem(header);
            row->setText(0, item.key);
            row->setText(1, item.value);
            row->setFont(1, valueFont);
            if (!item.tooltip.isEmpty()) {
                row->setToolTip(0, item.tooltip);
                row->setToolTip(1, item.tooltip);
            } else if (item.value.size() > 60) {
                row->setToolTip(1, item.value);
            }
        }
    }

    expandAllGroups();
    applyFilter(m_filter->text());
}

void PropertyTable::expandAllGroups()
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        m_tree->topLevelItem(i)->setExpanded(true);
}

void PropertyTable::applyFilter(const QString &text)
{
    const QString needle = text.trimmed().toLower();

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = m_tree->topLevelItem(i);
        int visibleChildren = 0;

        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *row = group->child(j);
            const bool match = needle.isEmpty()
                               || row->text(0).toLower().contains(needle)
                               || row->text(1).toLower().contains(needle);
            row->setHidden(!match);
            if (match)
                ++visibleChildren;
        }

        // Keep a group visible if its own title matches, even with no rows.
        const bool titleMatch = !needle.isEmpty() && group->text(0).toLower().contains(needle);
        if (titleMatch && visibleChildren == 0) {
            for (int j = 0; j < group->childCount(); ++j)
                group->child(j)->setHidden(false);
            visibleChildren = group->childCount();
        }
        group->setHidden(visibleChildren == 0);
        group->setExpanded(true);
    }
}

void PropertyTable::copySelection()
{
    const auto selected = m_tree->selectedItems();
    if (selected.isEmpty())
        return;

    QStringList lines;
    for (QTreeWidgetItem *item : selected) {
        if (item->data(0, kGroupRole).toBool()) {
            lines << item->text(0);
            continue;
        }
        lines << QStringLiteral("%1\t%2").arg(item->text(0), item->text(1));
    }
    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
}

void PropertyTable::showContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    QMenu menu(this);

    if (item && !item->data(0, kGroupRole).toBool()) {
        menu.addAction(QStringLiteral("Copy value"), this, [item] {
            QApplication::clipboard()->setText(item->text(1));
        });
        menu.addAction(QStringLiteral("Copy name and value"), this, [item] {
            QApplication::clipboard()->setText(
                QStringLiteral("%1\t%2").arg(item->text(0), item->text(1)));
        });
        menu.addSeparator();
    }
    menu.addAction(QStringLiteral("Copy selection"), this, &PropertyTable::copySelection);
    menu.addAction(QStringLiteral("Copy everything"), this, [this] {
        QApplication::clipboard()->setText(toPlainText());
    });
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

QString PropertyTable::toPlainText() const
{
    QStringList lines;
    for (const PropertyGroup &group : m_groups) {
        if (group.isEmpty())
            continue;
        lines << QStringLiteral("[%1]").arg(group.title);
        for (const PropertyItem &item : group.items)
            lines << QStringLiteral("  %1: %2").arg(item.key, item.value);
        lines << QString();
    }
    return lines.join(QLatin1Char('\n'));
}
