#pragma once

#include <QDialog>
#include <QHash>
#include <QIcon>
#include <QStringList>
#include <QWidget>

#include <functional>

class QAction;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QSpinBox;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

namespace Ui {

QIcon icon(const char *name, const char *fallback = nullptr);
QTreeWidget *makeTree(const QStringList &headers, QWidget *parent);
/// Message boxes.
void error(QWidget *parent, const QString &title, const QString &text);
bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &yes = QString());

//
// A page of the Router window: a toolbar (Add, Remove, Enable, ...), a
// filter box as WinBox's "Find", and a list. Each page fills its list in
// refresh(); onShown() is called when it comes into view.
//
class Page : public QWidget
{
    Q_OBJECT

public:
    explicit Page(const QString &title, QWidget *parent = nullptr);
    QString title() const { return m_title; }
    virtual void refresh() = 0;
    virtual void onShown() { refresh(); }
    virtual void onHidden() {}

protected:
    QAction *addTool(const char *iconName, const QString &text, const std::function<void()> &fn, const QString &tip = QString());
    QAction *addSeparator();
    /// The list, with a Find box over it: rows that do not match are hidden.
    QTreeWidget *addList(const QStringList &headers);
    void addWidget(QWidget *w, int stretch = 0);
    void setStatus(const QString &text);
    QList<QTreeWidgetItem *> selected() const;
    QTreeWidgetItem *current() const;
    void applyFilter();
    /// Keeps the selection and scroll position while the list is refilled.
    void beginRefill();
    void endRefill();

    QToolBar *m_bar = nullptr;
    QTreeWidget *m_list = nullptr;
    QLineEdit *m_find = nullptr;
    QLabel *m_status = nullptr;
    QVBoxLayout *m_layout = nullptr;

private:
    QString m_title;
    QStringList m_keep;
    int m_scroll = 0;
};

//
// A dialog of labelled fields, built in a few lines.
//
class Form : public QDialog
{
    Q_OBJECT

public:
    explicit Form(const QString &title, QWidget *parent = nullptr);

    QLineEdit *line(const QString &key, const QString &label, const QString &value = QString(), const QString &placeholder = QString());
    QComboBox *combo(const QString &key, const QString &label, const QStringList &items, const QString &current = QString(),
                     bool editable = false);
    QCheckBox *check(const QString &key, const QString &label, bool checked = false);
    QSpinBox *spin(const QString &key, const QString &label, int value, int min, int max);
    void note(const QString &text);
    /// Checked when OK is pressed: an error message stops it.
    void setValidator(const std::function<QString()> &fn) { m_validate = fn; }

    QString value(const QString &key) const;
    bool isChecked(const QString &key) const;
    int number(const QString &key) const;

    QFormLayout *form() const { return m_form; }

protected:
    void accept() override;

private:
    QFormLayout *m_form = nullptr;
    QHash<QString, QWidget *> m_fields;
    std::function<QString()> m_validate;
};

} // namespace Ui
