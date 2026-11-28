#include "ui/UserDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

// The groups a desktop user usually belongs to (Debian's defaults for the
// first user), ticked for a new one.
const QStringList kDesktopGroups = {QStringLiteral("users"),   QStringLiteral("audio"),  QStringLiteral("video"),
                                    QStringLiteral("plugdev"), QStringLiteral("netdev"), QStringLiteral("cdrom"),
                                    QStringLiteral("bluetooth"), QStringLiteral("scanner"), QStringLiteral("lpadmin")};

QSpinBox *daysBox(int value, QWidget *parent)
{
    // -1 is "not set" in the shadow file; the special value text says so.
    auto *s = new QSpinBox(parent);
    s->setRange(-1, 99999);
    s->setSpecialValueText(QStringLiteral("not set"));
    s->setValue(value);
    s->setSuffix(QStringLiteral(" days"));
    return s;
}

} // namespace

UserDialog::UserDialog(const Accounts::Snapshot &snapshot, const Accounts::User *user, bool readOnly, QWidget *parent)
    : QDialog(parent),
      m_snapshot(snapshot),
      m_new(user == nullptr)
{
    if (user)
        m_before = *user;
    setWindowTitle(m_new ? QStringLiteral("New User") : QStringLiteral("%1 Properties").arg(user->name));
    resize(600, 560);

    // --- General
    auto *general = new QWidget(this);
    m_name = new QLineEdit(m_before.name, general);
    m_name->setPlaceholderText(QStringLiteral("login name, e.g. anna"));
    m_fullName = new QLineEdit(m_before.fullName, general);
    m_room = new QLineEdit(m_before.room, general);
    m_workPhone = new QLineEdit(m_before.workPhone, general);
    m_homePhone = new QLineEdit(m_before.homePhone, general);
    m_other = new QLineEdit(m_before.other, general);
    auto *generalForm = new QFormLayout(general);
    generalForm->addRow(QStringLiteral("&User name:"), m_name);
    generalForm->addRow(QStringLiteral("&Full name:"), m_fullName);
    generalForm->addRow(QStringLiteral("&Room:"), m_room);
    generalForm->addRow(QStringLiteral("&Work phone:"), m_workPhone);
    generalForm->addRow(QStringLiteral("&Home phone:"), m_homePhone);
    generalForm->addRow(QStringLiteral("&Other:"), m_other);
    if (!m_new) {
        auto *renameHint = new QLabel(QStringLiteral("Changing the user name renames the account (usermod -l); the "
                                                     "home folder keeps its name unless it is changed on the Account tab."),
                                      general);
        renameHint->setWordWrap(true);
        renameHint->setEnabled(false);
        generalForm->addRow(renameHint);
    }

    // --- Account
    auto *account = new QWidget(this);
    m_autoUid = new QCheckBox(QStringLiteral("next free"), account);
    m_uid = new QSpinBox(account);
    m_uid->setRange(1, 2147483647);
    m_uid->setValue(m_new ? snapshot.limits.uidMin : int(m_before.uid));
    m_autoUid->setChecked(m_new);
    m_autoUid->setVisible(m_new);
    m_uid->setEnabled(!m_new);
    connect(m_autoUid, &QCheckBox::toggled, m_uid, [this](bool on) { m_uid->setEnabled(!on); });
    auto *uidRow = new QHBoxLayout;
    uidRow->addWidget(m_uid);
    uidRow->addWidget(m_autoUid);
    uidRow->addStretch();

    m_primary = new QComboBox(account);
    if (m_new)
        m_primary->addItem(QStringLiteral("(a new group with the user's name)"), QString());
    for (const Accounts::Group &g : snapshot.groups)
        m_primary->addItem(QStringLiteral("%1 (%2)").arg(g.name).arg(g.gid), g.name);
    if (!m_new)
        m_primary->setCurrentIndex(m_primary->findData(m_before.primaryGroup));

    m_home = new QLineEdit(m_before.home, account);
    m_home->setPlaceholderText(QStringLiteral("/home/<user name>"));
    m_createOrMoveHome = new QCheckBox(m_new ? QStringLiteral("Create the home folder (from /etc/skel)")
                                             : QStringLiteral("Move the contents when the path changes"),
                                       account);
    m_createOrMoveHome->setChecked(true);

    m_shell = new QComboBox(account);
    m_shell->setEditable(true);
    m_shell->addItems(Accounts::shells());
    m_shell->setCurrentText(m_new ? QStringLiteral("/bin/bash") : m_before.shell);

    m_locked = new QCheckBox(QStringLiteral("Account is &locked (the password cannot be used)"), account);
    m_locked->setChecked(m_before.shadowKnown && m_before.password == Accounts::User::Password::Locked);
    m_locked->setVisible(!m_new);
    m_expiresOn = new QCheckBox(QStringLiteral("Account e&xpires on"), account);
    m_expires = new QDateEdit(m_before.expires.isValid() ? m_before.expires : QDate::currentDate().addYears(1), account);
    m_expires->setCalendarPopup(true);
    m_expires->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    m_expiresOn->setChecked(m_before.expires.isValid());
    m_expires->setEnabled(m_expiresOn->isChecked());
    connect(m_expiresOn, &QCheckBox::toggled, m_expires, &QWidget::setEnabled);
    auto *expiryRow = new QHBoxLayout;
    expiryRow->addWidget(m_expiresOn);
    expiryRow->addWidget(m_expires);
    expiryRow->addStretch();

    auto *accountForm = new QFormLayout;
    accountForm->addRow(QStringLiteral("UID:"), uidRow);
    accountForm->addRow(QStringLiteral("&Primary group:"), m_primary);
    accountForm->addRow(QStringLiteral("Home &folder:"), m_home);
    accountForm->addRow(QString(), m_createOrMoveHome);
    accountForm->addRow(QStringLiteral("&Shell:"), m_shell);
    accountForm->addRow(QString(), m_locked);
    accountForm->addRow(QString(), expiryRow);

    // Password rules (chage); for a new user they keep the system's defaults.
    auto *rules = new QGroupBox(QStringLiteral("Password rules"), account);
    m_min = daysBox(m_before.minDays, rules);
    m_max = daysBox(m_before.maxDays, rules);
    m_warn = daysBox(m_before.warnDays, rules);
    m_inactive = daysBox(m_before.inactiveDays, rules);
    m_mustChange = new QCheckBox(QStringLiteral("User must &change the password at the next login"), rules);
    m_mustChange->setChecked(m_before.mustChange);
    auto *rulesForm = new QFormLayout(rules);
    rulesForm->addRow(QStringLiteral("Minimum age:"), m_min);
    rulesForm->addRow(QStringLiteral("Maximum age:"), m_max);
    rulesForm->addRow(QStringLiteral("Warn before expiry:"), m_warn);
    rulesForm->addRow(QStringLiteral("Disable after expiry:"), m_inactive);
    rulesForm->addRow(m_mustChange);
    if (!m_new) {
        const QString last = m_before.mustChange ? QStringLiteral("must be changed at the next login")
            : m_before.lastChange.isValid()      ? m_before.lastChange.toString(Qt::ISODate)
                                                 : QStringLiteral("never");
        rulesForm->addRow(QStringLiteral("Last changed:"), new QLabel(last, rules));
    }
    // Without /etc/shadow (not root) there is nothing true to show here.
    rules->setVisible(m_new ? false : m_before.shadowKnown);

    auto *accountLayout = new QVBoxLayout(account);
    accountLayout->addLayout(accountForm);
    accountLayout->addWidget(rules);
    accountLayout->addStretch();

    // --- Member Of
    auto *memberOf = new QWidget(this);
    m_groups = new QListWidget(memberOf);
    for (const Accounts::Group &g : snapshot.groups) {
        auto *item = new QListWidgetItem(QStringLiteral("%1 (%2)%3").arg(g.name).arg(g.gid)
                                             .arg(g.system ? QString() : QStringLiteral("  ·  user group")),
                                         m_groups);
        item->setData(Qt::UserRole, g.name);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        const bool member = m_new ? kDesktopGroups.contains(g.name) : m_before.groups.contains(g.name);
        item->setCheckState(member ? Qt::Checked : Qt::Unchecked);
        if (g.name == QLatin1String("sudo") || g.name == QLatin1String("wheel"))
            item->setToolTip(QStringLiteral("Members may run commands as root with sudo."));
    }
    auto *memberHint = new QLabel(QStringLiteral("Supplementary groups. Changes apply at the user's next login."),
                                  memberOf);
    memberHint->setEnabled(false);
    auto *memberLayout = new QVBoxLayout(memberOf);
    memberLayout->addWidget(m_groups);
    memberLayout->addWidget(memberHint);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(general, QStringLiteral("General"));
    tabs->addTab(account, QStringLiteral("Account"));

    if (m_new) {
        auto *pw = new QWidget(this);
        m_password = new QLineEdit(pw);
        m_password->setEchoMode(QLineEdit::Password);
        m_confirm = new QLineEdit(pw);
        m_confirm->setEchoMode(QLineEdit::Password);
        auto *mustChangeNew = new QCheckBox(QStringLiteral("User must change the password at the next login"), pw);
        connect(mustChangeNew, &QCheckBox::toggled, m_mustChange, &QCheckBox::setChecked);
        auto *pwForm = new QFormLayout(pw);
        pwForm->addRow(QStringLiteral("&Password:"), m_password);
        pwForm->addRow(QStringLiteral("C&onfirm:"), m_confirm);
        pwForm->addRow(mustChangeNew);
        auto *pwHint = new QLabel(QStringLiteral("Without a password the account is created locked; set one later "
                                                 "with Set Password."),
                                  pw);
        pwHint->setWordWrap(true);
        pwHint->setEnabled(false);
        pwForm->addRow(pwHint);
        tabs->insertTab(1, pw, QStringLiteral("Password"));
    }
    tabs->addTab(memberOf, QStringLiteral("Member Of"));

    m_problem = new QLabel(this);
    m_problem->setStyleSheet(QStringLiteral("color: #b91c1c"));
    m_problem->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(readOnly ? QDialogButtonBox::Close
                                                  : QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    if (readOnly) {
        for (QWidget *w : findChildren<QWidget *>()) {
            if (qobject_cast<QLineEdit *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QSpinBox *>(w)
                || qobject_cast<QDateEdit *>(w) || qobject_cast<QCheckBox *>(w))
                w->setEnabled(false);
        }
        for (int i = 0; i < m_groups->count(); ++i)
            m_groups->item(i)->setFlags(m_groups->item(i)->flags() & ~Qt::ItemIsUserCheckable);
    }
}

QString UserDialog::validate() const
{
    const QString name = m_name->text().trimmed();
    if (const QString why = AccountTool::checkName(name); !why.isEmpty())
        return QStringLiteral("User name: %1").arg(why);
    for (const Accounts::User &u : m_snapshot.users) {
        if (u.name == name && (m_new || name != m_before.name))
            return QStringLiteral("A user named %1 exists already.").arg(name);
        if (!m_autoUid->isChecked() && int(u.uid) == m_uid->value() && (m_new || u.name != m_before.name))
            return QStringLiteral("UID %1 belongs to %2 already.").arg(m_uid->value()).arg(u.name);
    }
    if (m_new && m_primary->currentData().toString().isEmpty()) {
        for (const Accounts::Group &g : m_snapshot.groups) {
            if (g.name == name)
                return QStringLiteral("A group named %1 exists already: choose it as the primary group.").arg(name);
        }
    }
    if (m_new && m_password->text() != m_confirm->text())
        return QStringLiteral("The passwords do not match.");
    if (!m_shell->currentText().startsWith(u'/'))
        return QStringLiteral("The shell must be a full path.");
    if (!m_home->text().trimmed().isEmpty() && !m_home->text().trimmed().startsWith(u'/'))
        return QStringLiteral("The home folder must be a full path.");
    return QString();
}

void UserDialog::accept()
{
    const QString why = validate();
    if (!why.isEmpty()) {
        m_problem->setText(why);
        return;
    }
    QDialog::accept();
}

AccountTool::NewUser UserDialog::newUser() const
{
    AccountTool::NewUser u;
    u.name = m_name->text().trimmed();
    u.fullName = m_fullName->text();
    u.room = m_room->text();
    u.workPhone = m_workPhone->text();
    u.homePhone = m_homePhone->text();
    u.other = m_other->text();
    u.password = m_password ? m_password->text() : QString();
    u.mustChangePassword = m_mustChange->isChecked();
    u.createHome = m_createOrMoveHome->isChecked();
    u.home = m_home->text().trimmed();
    u.shell = m_shell->currentText().trimmed();
    u.uid = m_autoUid->isChecked() ? 0 : uint(m_uid->value());
    u.primaryGroup = m_primary->currentData().toString();
    for (int i = 0; i < m_groups->count(); ++i) {
        if (m_groups->item(i)->checkState() == Qt::Checked)
            u.groups << m_groups->item(i)->data(Qt::UserRole).toString();
    }
    u.expires = m_expiresOn->isChecked() ? m_expires->date() : QDate();
    return u;
}

AccountTool::UserEdit UserDialog::edit() const
{
    AccountTool::UserEdit e;
    e.name = m_name->text().trimmed();
    e.fullName = m_fullName->text();
    e.room = m_room->text();
    e.workPhone = m_workPhone->text();
    e.homePhone = m_homePhone->text();
    e.other = m_other->text();
    e.home = m_home->text().trimmed();
    e.moveHome = m_createOrMoveHome->isChecked();
    e.shell = m_shell->currentText().trimmed();
    e.uid = uint(m_uid->value());
    e.primaryGroup = m_primary->currentData().toString();
    for (int i = 0; i < m_groups->count(); ++i) {
        if (m_groups->item(i)->checkState() == Qt::Checked)
            e.groups << m_groups->item(i)->data(Qt::UserRole).toString();
    }
    e.locked = m_locked->isChecked();
    e.expires = m_expiresOn->isChecked() ? m_expires->date() : QDate();
    e.minDays = m_min->value();
    e.maxDays = m_max->value();
    e.warnDays = m_warn->value();
    e.inactiveDays = m_inactive->value();
    e.mustChangePassword = m_mustChange->isChecked();
    return e;
}

Commands UserDialog::commands() const
{
    return m_new ? AccountTool::createUser(newUser()) : AccountTool::editUser(m_before, edit());
}
