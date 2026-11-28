#include "ui/GroupDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QVBoxLayout>

GroupDialog::GroupDialog(const Accounts::Snapshot &snapshot, const Accounts::Group *group, bool readOnly,
                         QWidget *parent)
    : QDialog(parent),
      m_snapshot(snapshot),
      m_new(group == nullptr)
{
    if (group)
        m_before = *group;
    setWindowTitle(m_new ? QStringLiteral("New Group") : QStringLiteral("%1 Properties").arg(group->name));
    resize(460, 520);

    m_name = new QLineEdit(m_before.name, this);
    m_autoGid = new QCheckBox(QStringLiteral("next free"), this);
    m_gid = new QSpinBox(this);
    m_gid->setRange(1, 2147483647);
    m_gid->setValue(m_new ? snapshot.limits.gidMin : int(m_before.gid));
    m_autoGid->setChecked(m_new);
    m_autoGid->setVisible(m_new);
    m_gid->setEnabled(!m_new);
    connect(m_autoGid, &QCheckBox::toggled, m_gid, [this](bool on) { m_gid->setEnabled(!on); });
    auto *gidRow = new QHBoxLayout;
    gidRow->addWidget(m_gid);
    gidRow->addWidget(m_autoGid);
    gidRow->addStretch();

    m_members = new QListWidget(this);
    for (const Accounts::User &u : snapshot.users) {
        auto *item = new QListWidgetItem(u.fullName.isEmpty() ? u.name : QStringLiteral("%1 (%2)").arg(u.name, u.fullName),
                                         m_members);
        item->setData(Qt::UserRole, u.name);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_before.members.contains(u.name) ? Qt::Checked : Qt::Unchecked);
        if (u.system)
            item->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
    }

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Group &name:"), m_name);
    form->addRow(QStringLiteral("GID:"), gidRow);
    form->addRow(QStringLiteral("&Members:"), m_members);
    if (!m_before.primaryOf.isEmpty()) {
        auto *primary = new QLabel(QStringLiteral("Primary group of: %1 (not listed above; that is set on the user)")
                                       .arg(m_before.primaryOf.join(QStringLiteral(", "))),
                                   this);
        primary->setWordWrap(true);
        primary->setEnabled(false);
        form->addRow(primary);
    }

    m_problem = new QLabel(this);
    m_problem->setStyleSheet(QStringLiteral("color: #b91c1c"));
    m_problem->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(readOnly ? QDialogButtonBox::Close
                                                  : QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    if (readOnly) {
        m_name->setEnabled(false);
        m_gid->setEnabled(false);
        for (int i = 0; i < m_members->count(); ++i)
            m_members->item(i)->setFlags(m_members->item(i)->flags() & ~Qt::ItemIsUserCheckable);
    }
}

QStringList GroupDialog::members() const
{
    QStringList out;
    for (int i = 0; i < m_members->count(); ++i) {
        if (m_members->item(i)->checkState() == Qt::Checked)
            out << m_members->item(i)->data(Qt::UserRole).toString();
    }
    return out;
}

void GroupDialog::accept()
{
    const QString name = m_name->text().trimmed();
    QString why = AccountTool::checkName(name);
    if (why.isEmpty()) {
        for (const Accounts::Group &g : m_snapshot.groups) {
            if (g.name == name && (m_new || name != m_before.name)) {
                why = QStringLiteral("A group named %1 exists already.").arg(name);
                break;
            }
            if (!m_autoGid->isChecked() && int(g.gid) == m_gid->value() && (m_new || g.name != m_before.name)) {
                why = QStringLiteral("GID %1 belongs to %2 already.").arg(m_gid->value()).arg(g.name);
                break;
            }
        }
    } else {
        why = QStringLiteral("Group name: %1").arg(why);
    }
    if (!why.isEmpty()) {
        m_problem->setText(why);
        return;
    }
    QDialog::accept();
}

Commands GroupDialog::commands() const
{
    const QString name = m_name->text().trimmed();
    if (m_new)
        return AccountTool::createGroup(name, m_autoGid->isChecked() ? 0 : uint(m_gid->value()), members());
    return AccountTool::editGroup(m_before, name, uint(m_gid->value()), members());
}

// --------------------------------------------------------------- password

PasswordDialog::PasswordDialog(const QString &user, QWidget *parent)
    : QDialog(parent),
      m_user(user)
{
    setWindowTitle(QStringLiteral("Set Password for %1").arg(user));
    m_password = new QLineEdit(this);
    m_password->setEchoMode(QLineEdit::Password);
    m_confirm = new QLineEdit(this);
    m_confirm->setEchoMode(QLineEdit::Password);
    m_mustChange = new QCheckBox(QStringLiteral("User must change the password at the next login"), this);
    m_problem = new QLabel(this);
    m_problem->setStyleSheet(QStringLiteral("color: #b91c1c"));
    auto *hint = new QLabel(QStringLiteral("Setting a password also unlocks an account that was locked by having "
                                           "none. Files the user encrypted with the old one (a keyring, for "
                                           "example) may not open with the new one."),
                            this);
    hint->setWordWrap(true);
    hint->setEnabled(false);
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("&New password:"), m_password);
    form->addRow(QStringLiteral("&Confirm:"), m_confirm);
    form->addRow(m_mustChange);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(hint);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    resize(420, 0);
}

void PasswordDialog::accept()
{
    if (m_password->text().isEmpty()) {
        m_problem->setText(QStringLiteral("Enter a password."));
        return;
    }
    if (m_password->text() != m_confirm->text()) {
        m_problem->setText(QStringLiteral("The passwords do not match."));
        return;
    }
    QDialog::accept();
}

Commands PasswordDialog::commands() const
{
    return AccountTool::setPassword(m_user, m_password->text(), m_mustChange->isChecked());
}
