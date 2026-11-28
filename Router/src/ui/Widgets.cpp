#include "ui/Widgets.h"

#include "lcp/AppShell.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

QIcon Ui::icon(const char *name, const char *fallback)
{
    QIcon i = QIcon::fromTheme(QLatin1String(name));
    if (i.isNull() && fallback)
        i = QIcon::fromTheme(QLatin1String(fallback));
    return i;
}

QTreeWidget *Ui::makeTree(const QStringList &headers, QWidget *parent)
{
    auto *t = new QTreeWidget(parent);
    t->setHeaderLabels(headers);
    t->setRootIsDecorated(false);
    t->setUniformRowHeights(true);
    t->setAlternatingRowColors(true);
    t->setSelectionMode(QAbstractItemView::ExtendedSelection);
    t->setSortingEnabled(false);
    t->header()->setStretchLastSection(true);
    t->header()->setSectionResizeMode(QHeaderView::Interactive);
    return t;
}

void Ui::error(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox::warning(parent, title, text);
}

bool Ui::confirm(QWidget *parent, const QString &title, const QString &text, const QString &yes)
{
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Cancel, parent);
    QPushButton *ok = box.addButton(yes.isEmpty() ? QStringLiteral("OK") : yes, QMessageBox::AcceptRole);
    box.setDefaultButton(ok);
    box.exec();
    return box.clickedButton() == ok;
}

// ----------------------------------------------------------------- Page

Ui::Page::Page(const QString &title, QWidget *parent)
    : QWidget(parent),
      m_title(title)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_bar = new QToolBar(this);
    m_bar->setIconSize(QSize(16, 16));
    m_bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_layout->addWidget(m_bar);
    m_status = new QLabel(this);
    m_status->setContentsMargins(6, 3, 6, 3);
}

QAction *Ui::Page::addTool(const char *iconName, const QString &text, const std::function<void()> &fn, const QString &tip)
{
    QAction *a = m_bar->addAction(icon(iconName), text);
    if (!tip.isEmpty())
        a->setToolTip(tip);
    connect(a, &QAction::triggered, this, [fn] { fn(); });
    return a;
}

QAction *Ui::Page::addSeparator()
{
    return m_bar->addSeparator();
}

QTreeWidget *Ui::Page::addList(const QStringList &headers)
{
    m_find = new QLineEdit(this);
    m_find->setPlaceholderText(QStringLiteral("Find"));
    m_find->setClearButtonEnabled(true);
    m_find->setMaximumWidth(220);
    auto *spacer = new QWidget(this);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_bar->addWidget(spacer);
    m_bar->addWidget(m_find);
    m_list = makeTree(headers, this);
    m_layout->addWidget(m_list, 1);
    m_layout->addWidget(m_status);
    connect(m_find, &QLineEdit::textChanged, this, &Page::applyFilter);
    return m_list;
}

void Ui::Page::addWidget(QWidget *w, int stretch)
{
    m_layout->insertWidget(m_layout->indexOf(m_status) >= 0 ? m_layout->indexOf(m_status) : m_layout->count(), w, stretch);
}

void Ui::Page::setStatus(const QString &text)
{
    if (m_layout->indexOf(m_status) < 0)
        m_layout->addWidget(m_status);
    m_status->setText(text);
}

QList<QTreeWidgetItem *> Ui::Page::selected() const
{
    return m_list ? m_list->selectedItems() : QList<QTreeWidgetItem *>();
}

QTreeWidgetItem *Ui::Page::current() const
{
    const auto s = selected();
    return s.isEmpty() ? (m_list ? m_list->currentItem() : nullptr) : s.first();
}

void Ui::Page::applyFilter()
{
    if (!m_list || !m_find)
        return;
    const QString f = m_find->text().trimmed();
    const std::function<bool(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *it) -> bool {
        bool childShown = false;
        for (int i = 0; i < it->childCount(); ++i)
            childShown |= visit(it->child(i));
        bool match = f.isEmpty();
        for (int c = 0; !match && c < it->columnCount(); ++c)
            match = it->text(c).contains(f, Qt::CaseInsensitive);
        it->setHidden(!(match || childShown));
        return match || childShown;
    };
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        visit(m_list->topLevelItem(i));
}

void Ui::Page::beginRefill()
{
    m_keep.clear();
    for (QTreeWidgetItem *it : selected())
        m_keep << it->data(0, Qt::UserRole + 99).toString();
    m_scroll = m_list->verticalScrollBar()->value();
    m_list->setUpdatesEnabled(false);
}

void Ui::Page::endRefill()
{
    // Items carry a key in UserRole+99 to find them again.
    QTreeWidgetItemIterator it(m_list);
    for (; *it; ++it)
        if (!m_keep.isEmpty() && m_keep.contains((*it)->data(0, Qt::UserRole + 99).toString()))
            (*it)->setSelected(true);
    applyFilter();
    m_list->setUpdatesEnabled(true);
    m_list->verticalScrollBar()->setValue(m_scroll);
}

// ----------------------------------------------------------------- Form

Ui::Form::Form(const QString &title, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    auto *v = new QVBoxLayout(this);
    m_form = new QFormLayout;
    m_form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    v->addLayout(m_form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &Form::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);
    setMinimumWidth(420);
}

QLineEdit *Ui::Form::line(const QString &key, const QString &label, const QString &value, const QString &placeholder)
{
    auto *e = new QLineEdit(value, this);
    e->setPlaceholderText(placeholder);
    m_form->addRow(label, e);
    m_fields.insert(key, e);
    return e;
}

QComboBox *Ui::Form::combo(const QString &key, const QString &label, const QStringList &items, const QString &current, bool editable)
{
    auto *c = new QComboBox(this);
    c->setEditable(editable);
    c->addItems(items);
    if (!current.isEmpty()) {
        const int i = c->findText(current);
        if (i >= 0)
            c->setCurrentIndex(i);
        else if (editable)
            c->setEditText(current);
    }
    m_form->addRow(label, c);
    m_fields.insert(key, c);
    return c;
}

QCheckBox *Ui::Form::check(const QString &key, const QString &label, bool checked)
{
    auto *c = new QCheckBox(label, this);
    c->setChecked(checked);
    m_form->addRow(QString(), c);
    m_fields.insert(key, c);
    return c;
}

QSpinBox *Ui::Form::spin(const QString &key, const QString &label, int value, int min, int max)
{
    auto *s = new QSpinBox(this);
    s->setRange(min, max);
    s->setValue(value);
    m_form->addRow(label, s);
    m_fields.insert(key, s);
    return s;
}

void Ui::Form::note(const QString &text)
{
    auto *l = new QLabel(text, this);
    l->setWordWrap(true);
    l->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    m_form->addRow(l);
}

QString Ui::Form::value(const QString &key) const
{
    QWidget *w = m_fields.value(key);
    if (auto *e = qobject_cast<QLineEdit *>(w))
        return e->text().trimmed();
    if (auto *c = qobject_cast<QComboBox *>(w))
        return c->currentText().trimmed();
    if (auto *s = qobject_cast<QSpinBox *>(w))
        return QString::number(s->value());
    return QString();
}

bool Ui::Form::isChecked(const QString &key) const
{
    auto *c = qobject_cast<QCheckBox *>(m_fields.value(key));
    return c && c->isChecked();
}

int Ui::Form::number(const QString &key) const
{
    auto *s = qobject_cast<QSpinBox *>(m_fields.value(key));
    return s ? s->value() : value(key).toInt();
}

void Ui::Form::accept()
{
    if (m_validate) {
        const QString e = m_validate();
        if (!e.isEmpty()) {
            error(this, windowTitle(), e);
            return;
        }
    }
    QDialog::accept();
}
