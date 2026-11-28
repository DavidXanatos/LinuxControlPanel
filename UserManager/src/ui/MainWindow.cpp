#include "ui/MainWindow.h"

#include "model/AccountModels.h"
#include "ui/GroupDialog.h"
#include "lcp/RootRestart.h"
#include "ui/UserDialog.h"
#include "lcp/AppShell.h"
#include "lcp/InfoBanner.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

QTableView *makeTable(QAbstractItemModel *model, QWidget *parent)
{
    auto *t = new QTableView(parent);
    t->setModel(model);
    t->setSortingEnabled(true);
    t->sortByColumn(0, Qt::AscendingOrder);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    t->setShowGrid(false);
    t->setWordWrap(false);
    t->setContextMenuPolicy(Qt::CustomContextMenu);
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setDefaultSectionSize(t->fontMetrics().height() + 8);
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setStretchLastSection(true);
    return t;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_root(Accounts::isRoot()),
      m_desktopUser(Accounts::desktopUser()),
      m_watcher(new QFutureWatcher<Accounts::Snapshot>(this)),
      m_runner(new CommandRunner(this)),
      m_rootRestart(new RootRestart(this)),
      m_users(new UserModel(this)),
      m_groups(new GroupModel(this)),
      m_userProxy(new AccountFilterProxy(this)),
      m_groupProxy(new AccountFilterProxy(this))
{
    setWindowTitle(m_root ? QStringLiteral("Users and Groups (root)") : QStringLiteral("Users and Groups"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("system-users"), Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon)));
    m_userProxy->setSourceModel(m_users);
    m_groupProxy->setSourceModel(m_groups);

    createActions();
    createWidgets();
    createMenus();
    createToolBar();

    connect(m_watcher, &QFutureWatcher<Accounts::Snapshot>::finished, this, &MainWindow::onRead);
    connect(m_runner, &CommandRunner::progress, this, [this](const QString &what) {
        statusBar()->showMessage(what + QStringLiteral("…"));
        updateActions();
    });
    connect(m_runner, &CommandRunner::finished, this, [this](bool ok, const QString &message) {
        if (!ok)
            QMessageBox::warning(this, QStringLiteral("Users and Groups"), message);
        else
            statusBar()->showMessage(QStringLiteral("Done."), 4000);
        refresh();
    });
    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_userTable->horizontalHeader()->restoreState(settings.value(QStringLiteral("window/userColumns")).toByteArray());
    m_groupTable->horizontalHeader()->restoreState(settings.value(QStringLiteral("window/groupColumns")).toByteArray());

    updateActions();
    refresh();
}

MainWindow::~MainWindow()
{
    if (m_watcher->isRunning())
        m_watcher->waitForFinished();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/userColumns"), m_userTable->horizontalHeader()->saveState());
    settings.setValue(QStringLiteral("window/groupColumns"), m_groupTable->horizontalHeader()->saveState());
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_newUserAction = new QAction(Lcp::themedIcon("list-add-user", QStyle::SP_FileDialogNewFolder), QStringLiteral("New &User…"), this);
    m_newUserAction->setShortcut(QKeySequence::New);
    connect(m_newUserAction, &QAction::triggered, this, &MainWindow::newUser);
    m_newGroupAction = new QAction(Lcp::themedIcon("resource-group-new", QStyle::SP_FileDialogNewFolder), QStringLiteral("New &Group…"), this);
    connect(m_newGroupAction, &QAction::triggered, this, &MainWindow::newGroup);
    m_propertiesAction = new QAction(Lcp::themedIcon("document-properties", QStyle::SP_FileDialogDetailedView), QStringLiteral("&Properties"), this);
    m_propertiesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    connect(m_propertiesAction, &QAction::triggered, this, &MainWindow::openProperties);
    m_deleteAction = new QAction(Lcp::themedIcon("edit-delete", QStyle::SP_TrashIcon), QStringLiteral("&Delete…"), this);
    m_deleteAction->setShortcut(QKeySequence::Delete);
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteSelected);
    m_passwordAction = new QAction(Lcp::themedIcon("dialog-password", QStyle::SP_DialogApplyButton), QStringLiteral("Set Pass&word…"), this);
    connect(m_passwordAction, &QAction::triggered, this, &MainWindow::setPassword);
    m_lockAction = new QAction(Lcp::themedIcon("object-locked", QStyle::SP_MessageBoxWarning), QStringLiteral("&Lock"), this);
    connect(m_lockAction, &QAction::triggered, this, &MainWindow::toggleLock);
    m_refreshAction = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Re&fresh"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refresh);
    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, m_rootRestart, [this] { m_rootRestart->start(); });
}

void MainWindow::createWidgets()
{
    m_nav = new QTreeWidget(this);
    m_nav->setHeaderHidden(true);
    auto *users = new QTreeWidgetItem(m_nav, {QStringLiteral("Users")});
    users->setIcon(0, Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon));
    auto *groups = new QTreeWidgetItem(m_nav, {QStringLiteral("Groups")});
    groups->setIcon(0, Lcp::themedIcon("system-users", QStyle::SP_DirIcon));
    m_nav->setCurrentItem(users);

    m_userTable = makeTable(m_userProxy, this);
    m_userTable->horizontalHeader()->resizeSection(UserModel::NameColumn, 150);
    m_userTable->horizontalHeader()->resizeSection(UserModel::FullNameColumn, 170);
    m_userTable->horizontalHeader()->resizeSection(UserModel::UidColumn, 60);
    m_userTable->horizontalHeader()->resizeSection(UserModel::GroupsColumn, 220);
    m_userTable->horizontalHeader()->resizeSection(UserModel::HomeColumn, 170);
    m_userTable->horizontalHeader()->resizeSection(UserModel::StatusColumn, 120);
    m_groupTable = makeTable(m_groupProxy, this);
    m_groupTable->horizontalHeader()->resizeSection(GroupModel::NameColumn, 180);
    m_groupTable->horizontalHeader()->resizeSection(GroupModel::GidColumn, 70);
    m_groupTable->horizontalHeader()->resizeSection(GroupModel::MembersColumn, 400);
    for (QTableView *t : {m_userTable, m_groupTable}) {
        connect(t, &QTableView::doubleClicked, this, &MainWindow::openProperties);
        connect(t, &QTableView::customContextMenuRequested, this, &MainWindow::showContextMenu);
        connect(t->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::updateActions);
    }

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_userTable);
    m_stack->addWidget(m_groupTable);
    connect(m_nav, &QTreeWidget::currentItemChanged, this, [this, users] {
        m_stack->setCurrentIndex(m_nav->currentItem() == users ? 0 : 1);
        updateActions();
        updateStatus();
    });

    // Read-only: say why, and how to change that.
    m_banner = new Lcp::InfoBanner(this, Lcp::InfoBanner::Kind::Warning);
    m_banner->setText(QStringLiteral("<b>Read-only.</b> Creating, changing and deleting accounts needs "
                                                 "root, and so does the password state (it is in /etc/shadow)."));
    m_banner->setRootRestart(m_rootRestart);
    m_banner->setVisible(!m_root);

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    rightLayout->addWidget(m_banner);
    rightLayout->addWidget(m_stack, 1);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(m_nav);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({170, 1100});
    setCentralWidget(splitter);

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    resize(1280, 760);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *action = menuBar()->addMenu(QStringLiteral("&Action"));
    action->addAction(m_newUserAction);
    action->addAction(m_newGroupAction);
    action->addSeparator();
    action->addAction(m_passwordAction);
    action->addAction(m_lockAction);
    action->addAction(m_deleteAction);
    action->addSeparator();
    action->addAction(m_propertiesAction);
    action->addAction(m_refreshAction);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    QAction *system = view->addAction(QStringLiteral("Show &Service Accounts"));
    system->setCheckable(true);
    connect(system, &QAction::toggled, this, [this](bool on) { m_showSystem->setChecked(on); });
    QAction *find = view->addAction(QStringLiteral("&Find…"), this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    find->setShortcut(QKeySequence::Find);

    Lcp::addHelpMenu(this, QStringLiteral("Users and Groups"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_newUserAction);
    bar->addAction(m_newGroupAction);
    bar->addSeparator();
    bar->addAction(m_propertiesAction);
    bar->addAction(m_passwordAction);
    bar->addAction(m_lockAction);
    bar->addAction(m_deleteAction);
    bar->addSeparator();
    bar->addAction(m_refreshAction);
    bar->addSeparator();
    m_showSystem = new QCheckBox(QStringLiteral("Service accounts"), this);
    m_showSystem->setToolTip(QStringLiteral("Also show the accounts daemons run as (www-data, messagebus, ...)"));
    connect(m_showSystem, &QCheckBox::toggled, this, [this](bool on) {
        m_userProxy->setShowSystem(on);
        m_groupProxy->setShowSystem(on);
        updateStatus();
    });
    bar->addWidget(m_showSystem);
    bar->addSeparator();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Find…  (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(220);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_userProxy->setSearchText(text);
        m_groupProxy->setSearchText(text);
        updateStatus();
    });
    bar->addWidget(m_search);
}

// ---------------------------------------------------------------- reading

void MainWindow::refresh()
{
    if (m_watcher->isRunning())
        return;
    if (m_pendingSelect.isEmpty())
        m_pendingSelect = currentName();
    m_watcher->setFuture(QtConcurrent::run([] { return Accounts::read(); }));
}

void MainWindow::onRead()
{
    m_snapshot = m_watcher->result();
    m_users->setUsers(m_snapshot.users);
    m_groups->setGroups(m_snapshot.groups);
    // Put the selection back, or on what was just created / renamed.
    const QString select = m_pendingSelect;
    m_pendingSelect.clear();
    QTableView *table = currentTable();
    auto *proxy = static_cast<QSortFilterProxyModel *>(table->model());
    for (int r = 0; r < proxy->rowCount(); ++r) {
        if (proxy->index(r, 0).data(UserModel::NameRole).toString() == select) {
            table->setCurrentIndex(proxy->index(r, 0));
            break;
        }
    }
    if (!table->currentIndex().isValid() && proxy->rowCount() > 0)
        table->setCurrentIndex(proxy->index(0, 0));
    if (!m_snapshot.error.isEmpty())
        statusBar()->showMessage(m_snapshot.error, 8000);
    updateActions();
    updateStatus();
}

bool MainWindow::showingUsers() const
{
    return m_stack->currentIndex() == 0;
}

QTableView *MainWindow::currentTable() const
{
    return showingUsers() ? m_userTable : m_groupTable;
}

QString MainWindow::currentName() const
{
    const QModelIndex idx = currentTable()->currentIndex();
    return idx.isValid() ? idx.siblingAtColumn(0).data(UserModel::NameRole).toString() : QString();
}

const Accounts::User *MainWindow::currentUser() const
{
    return showingUsers() ? m_users->find(currentName()) : nullptr;
}

const Accounts::Group *MainWindow::currentGroup() const
{
    return showingUsers() ? nullptr : m_groups->find(currentName());
}

void MainWindow::updateActions()
{
    const bool idle = !m_runner->isBusy();
    const bool can = m_root && idle;
    const Accounts::User *u = currentUser();
    const Accounts::Group *g = currentGroup();
    m_newUserAction->setEnabled(can);
    m_newGroupAction->setEnabled(can);
    m_propertiesAction->setEnabled(u || g);
    m_deleteAction->setEnabled(can && (u || g));
    m_passwordAction->setEnabled(can && u);
    const bool locked = u && u->shadowKnown && u->password == Accounts::User::Password::Locked;
    m_lockAction->setText(locked ? QStringLiteral("Un&lock") : QStringLiteral("&Lock"));
    m_lockAction->setIcon(locked ? Lcp::themedIcon("object-unlocked", QStyle::SP_DialogApplyButton)
                                 : Lcp::themedIcon("object-locked", QStyle::SP_MessageBoxWarning));
    m_lockAction->setEnabled(can && u && u->shadowKnown);
}

void MainWindow::updateStatus()
{
    int people = 0;
    for (const Accounts::User &u : m_snapshot.users)
        people += !u.system;
    QString text = showingUsers()
        ? QStringLiteral("%1 users (%2 people, %3 service and system accounts) — %4 shown")
              .arg(m_snapshot.users.size())
              .arg(people)
              .arg(m_snapshot.users.size() - people)
              .arg(m_userProxy->rowCount())
        : QStringLiteral("%1 groups — %2 shown").arg(m_snapshot.groups.size()).arg(m_groupProxy->rowCount());
    if (!m_snapshot.shadowReadable)
        text += QStringLiteral("  ·  password state unknown (not root)");
    m_statusLabel->setText(text);
}

// ---------------------------------------------------------------- changes

void MainWindow::run(const Commands &commands, const QString &select)
{
    if (commands.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Nothing changed."), 3000);
        return;
    }
    m_pendingSelect = select;
    m_runner->run(commands);
    updateActions();
}

void MainWindow::newUser()
{
    if (!m_root)
        return;
    UserDialog dialog(m_snapshot, nullptr, false, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Commands c = dialog.commands();
    run(c, c.isEmpty() ? QString() : c.first().args.last());
}

void MainWindow::newGroup()
{
    if (!m_root)
        return;
    m_nav->setCurrentItem(m_nav->topLevelItem(1));
    GroupDialog dialog(m_snapshot, nullptr, false, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Commands c = dialog.commands();
    run(c, c.isEmpty() ? QString() : c.first().args.last());
}

void MainWindow::openProperties()
{
    if (const Accounts::User *u = currentUser()) {
        const Accounts::User before = *u;
        UserDialog dialog(m_snapshot, &before, !m_root, this);
        if (dialog.exec() != QDialog::Accepted || !m_root)
            return;
        const Commands c = dialog.commands();
        // Leaving sudo (or wheel) while this program's own person is the one
        // edited: they would lose the way to be root again.
        const bool self = before.name == m_desktopUser;
        for (const Command &cmd : c) {
            const qsizetype gi = cmd.args.indexOf(QStringLiteral("--groups"));
            if (!self || cmd.program != QLatin1String("usermod") || gi < 0)
                continue;
            const QStringList after = cmd.args.value(gi + 1).split(u',', Qt::SkipEmptyParts);
            for (const char *admin : {"sudo", "wheel"}) {
                if (before.groups.contains(QLatin1String(admin)) && !after.contains(QLatin1String(admin))
                    && QMessageBox::warning(this, QStringLiteral("Users and Groups"),
                                            QStringLiteral("This removes your own account from the %1 group: you could "
                                                           "no longer become root with sudo or this program. Continue?")
                                                .arg(QLatin1String(admin)),
                                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                           != QMessageBox::Yes)
                    return;
            }
        }
        // A renamed account is selected under its new name.
        QString select = before.name;
        for (const Command &cmd : c) {
            const qsizetype li = cmd.args.indexOf(QStringLiteral("--login"));
            if (li >= 0)
                select = cmd.args.value(li + 1);
        }
        run(c, select);
        return;
    }
    if (const Accounts::Group *g = currentGroup()) {
        const Accounts::Group before = *g;
        GroupDialog dialog(m_snapshot, &before, !m_root, this);
        if (dialog.exec() != QDialog::Accepted || !m_root)
            return;
        const Commands c = dialog.commands();
        QString select = before.name;
        for (const Command &cmd : c) {
            const qsizetype ni = cmd.args.indexOf(QStringLiteral("--new-name"));
            if (ni >= 0)
                select = cmd.args.value(ni + 1);
        }
        run(c, select);
    }
}

void MainWindow::deleteSelected()
{
    if (!m_root)
        return;
    if (const Accounts::User *u = currentUser()) {
        if (u->uid == 0) {
            QMessageBox::information(this, QStringLiteral("Delete User"), QStringLiteral("root cannot be deleted."));
            return;
        }
        if (u->name == m_desktopUser) {
            QMessageBox::information(this, QStringLiteral("Delete User"),
                                     QStringLiteral("This is your own account; it cannot be deleted from inside it."));
            return;
        }
        // Windows' warning, plus the one choice Linux adds: the home folder.
        QDialog ask(this);
        ask.setWindowTitle(QStringLiteral("Delete User"));
        auto *text = new QLabel(QStringLiteral("Delete the user <b>%1</b>%2?<br><br>A new user with the same name is a "
                                               "different account: files owned by this one's UID would not belong to it.%3")
                                    .arg(u->name.toHtmlEscaped(),
                                         u->fullName.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(u->fullName.toHtmlEscaped()),
                                         u->loggedIn ? QStringLiteral("<br><br><b>%1 is logged in now.</b>").arg(u->name.toHtmlEscaped())
                                                     : QString()),
                                &ask);
        text->setWordWrap(true);
        auto *removeHome = new QCheckBox(QStringLiteral("Also delete the home folder %1 and the mail spool").arg(u->home), &ask);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No, &ask);
        connect(buttons, &QDialogButtonBox::accepted, &ask, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &ask, &QDialog::reject);
        auto *layout = new QVBoxLayout(&ask);
        layout->addWidget(text);
        layout->addWidget(removeHome);
        layout->addWidget(buttons);
        if (ask.exec() != QDialog::Accepted)
            return;
        run(AccountTool::deleteUser(u->name, removeHome->isChecked()));
        return;
    }
    if (const Accounts::Group *g = currentGroup()) {
        if (!g->primaryOf.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("Delete Group"),
                                     QStringLiteral("%1 is the primary group of %2. Give them another primary group "
                                                    "first.").arg(g->name, g->primaryOf.join(QStringLiteral(", "))));
            return;
        }
        if (QMessageBox::question(this, QStringLiteral("Delete Group"),
                                  QStringLiteral("Delete the group %1%2?")
                                      .arg(g->name, g->members.isEmpty()
                                                        ? QString()
                                                        : QStringLiteral(" (members: %1)").arg(g->members.join(QStringLiteral(", ")))))
            != QMessageBox::Yes)
            return;
        run(AccountTool::deleteGroup(g->name));
    }
}

void MainWindow::setPassword()
{
    const Accounts::User *u = currentUser();
    if (!m_root || !u)
        return;
    PasswordDialog dialog(u->name, this);
    if (dialog.exec() == QDialog::Accepted)
        run(dialog.commands(), u->name);
}

void MainWindow::toggleLock()
{
    const Accounts::User *u = currentUser();
    if (!m_root || !u || !u->shadowKnown)
        return;
    const bool lock = u->password != Accounts::User::Password::Locked;
    if (lock && u->name == m_desktopUser) {
        QMessageBox::information(this, QStringLiteral("Lock"),
                                 QStringLiteral("This is your own account; locking it would lock you out."));
        return;
    }
    run(AccountTool::setLocked(u->name, lock), u->name);
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    QTableView *table = currentTable();
    const QModelIndex idx = table->indexAt(pos);
    if (idx.isValid())
        table->setCurrentIndex(idx);
    QMenu menu(this);
    if (showingUsers()) {
        menu.addAction(m_newUserAction);
        menu.addSeparator();
        menu.addAction(m_passwordAction);
        menu.addAction(m_lockAction);
    } else {
        menu.addAction(m_newGroupAction);
    }
    menu.addAction(m_deleteAction);
    menu.addSeparator();
    menu.addAction(m_refreshAction);
    menu.addAction(m_propertiesAction);
    menu.exec(table->viewport()->mapToGlobal(pos));
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Users and Groups"),
        QStringLiteral("<h3>Users and Groups for Linux</h3>"
                       "<p>A Windows Local Users and Groups work-alike: the accounts as getent reports them, "
                       "with /etc/shadow's password state and rules when running as root.</p>"
                       "<p>Changes are made with the system's own tools -- useradd, usermod, userdel, groupadd, "
                       "groupmod, groupdel, gpasswd, chpasswd, chage -- so the system's rules (login.defs, skel, "
                       "hooks) apply. Passwords reach chpasswd on its standard input only.</p>"
                       "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
}
