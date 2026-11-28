#pragma once

#include "core/AccountTool.h"
#include "core/Accounts.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;

/// A group: name, GID and members -- new or existing.
class GroupDialog : public QDialog
{
    Q_OBJECT

public:
    GroupDialog(const Accounts::Snapshot &snapshot, const Accounts::Group *group, bool readOnly,
                QWidget *parent = nullptr);
    Commands commands() const;

protected:
    void accept() override;

private:
    QStringList members() const;

    const Accounts::Snapshot &m_snapshot;
    bool m_new;
    Accounts::Group m_before;
    QLineEdit *m_name;
    QSpinBox *m_gid;
    QCheckBox *m_autoGid;
    QListWidget *m_members;
    QLabel *m_problem;
};

/// Set Password: twice, and whether it must be changed at the next login.
class PasswordDialog : public QDialog
{
    Q_OBJECT

public:
    PasswordDialog(const QString &user, QWidget *parent = nullptr);
    Commands commands() const;

protected:
    void accept() override;

private:
    QString m_user;
    QLineEdit *m_password;
    QLineEdit *m_confirm;
    QCheckBox *m_mustChange;
    QLabel *m_problem;
};
