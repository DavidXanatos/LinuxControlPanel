#pragma once

#include "core/AccountTool.h"
#include "core/Accounts.h"

#include <QFutureWatcher>
#include <QMainWindow>

namespace Lcp {
class InfoBanner;
}

class AccountFilterProxy;
class CommandRunner;
class GroupModel;
class RootRestart;
class UserModel;

class QAction;
class QCheckBox;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QTableView;
class QTreeWidget;

//
// Users and Groups, as Windows' Local Users and Groups: the two lists, and
// New / Properties / Delete / Set Password / Lock for them. Reading works for
// everyone; changes need root (the shadow tools refuse otherwise), so a user
// sees the accounts read-only with a bar offering Restart as root.
//
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void refresh();
    void onRead();
    void newUser();
    void newGroup();
    void openProperties();
    void deleteSelected();
    void setPassword();
    void toggleLock();
    void showContextMenu(const QPoint &pos);
    void showAbout();

private:
    void createActions();
    void createWidgets();
    void createMenus();
    void createToolBar();
    bool showingUsers() const;
    QTableView *currentTable() const;
    QString currentName() const;
    const Accounts::User *currentUser() const;
    const Accounts::Group *currentGroup() const;
    void run(const Commands &commands, const QString &select = QString());
    void updateActions();
    void updateStatus();

    bool m_root;
    QString m_desktopUser;
    Accounts::Snapshot m_snapshot;
    QFutureWatcher<Accounts::Snapshot> *m_watcher = nullptr;
    CommandRunner *m_runner = nullptr;
    RootRestart *m_rootRestart = nullptr;
    QString m_pendingSelect;

    UserModel *m_users = nullptr;
    GroupModel *m_groups = nullptr;
    AccountFilterProxy *m_userProxy = nullptr;
    AccountFilterProxy *m_groupProxy = nullptr;
    QTreeWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTableView *m_userTable = nullptr;
    QTableView *m_groupTable = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    QLineEdit *m_search = nullptr;
    QCheckBox *m_showSystem = nullptr;
    QLabel *m_statusLabel = nullptr;

    QAction *m_newUserAction = nullptr;
    QAction *m_newGroupAction = nullptr;
    QAction *m_propertiesAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_passwordAction = nullptr;
    QAction *m_lockAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;
};
