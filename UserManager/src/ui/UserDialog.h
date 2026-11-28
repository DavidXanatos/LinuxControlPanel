#pragma once

#include "core/AccountTool.h"
#include "core/Accounts.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;

//
// A user's properties, as Windows' Local Users and Groups has them: General
// (name and the GECOS parts), Account (UID, primary group, home, shell,
// locked, expiry, password rules), Password (new users only; an existing
// user's is set with Set Password) and Member Of. Builds the commands for the
// change; MainWindow runs them.
//
class UserDialog : public QDialog
{
    Q_OBJECT

public:
    /// \a user null: a new user.
    UserDialog(const Accounts::Snapshot &snapshot, const Accounts::User *user, bool readOnly,
               QWidget *parent = nullptr);

    Commands commands() const;

protected:
    void accept() override;

private:
    QString validate() const;
    AccountTool::NewUser newUser() const;
    AccountTool::UserEdit edit() const;

    const Accounts::Snapshot &m_snapshot;
    bool m_new;
    Accounts::User m_before;

    QLineEdit *m_name;
    QLineEdit *m_fullName, *m_room, *m_workPhone, *m_homePhone, *m_other;
    QSpinBox *m_uid;
    QCheckBox *m_autoUid;
    QComboBox *m_primary;
    QLineEdit *m_home;
    QCheckBox *m_createOrMoveHome;
    QComboBox *m_shell;
    QCheckBox *m_locked;
    QCheckBox *m_expiresOn;
    QDateEdit *m_expires;
    QSpinBox *m_min, *m_max, *m_warn, *m_inactive;
    QCheckBox *m_mustChange;
    QLineEdit *m_password = nullptr, *m_confirm = nullptr;
    QListWidget *m_groups;
    QLabel *m_problem;
};
