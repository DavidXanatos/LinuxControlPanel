#include "ui/MainWindow.h"

#include "core/CronSchedule.h"
#include "model/TaskModel.h"
#include "lcp/RootRestart.h"
#include "ui/TaskDialog.h"
#include "lcp/AppShell.h"
#include "lcp/InfoBanner.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTableView>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

constexpr int LibraryRole = Qt::UserRole;

QString esc(const QString &s)
{
    return s.toHtmlEscaped();
}

QString row(const QString &name, const QString &value)
{
    return value.isEmpty() ? QString()
                           : QStringLiteral("<tr><td style='padding-right:14px;color:gray'>%1</td><td>%2</td></tr>")
                                 .arg(esc(name), esc(value));
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_model(new TaskModel(this)),
      m_proxy(new TaskFilterProxy(this)),
      m_loader(new QFutureWatcher<Tasks::Listing>(this)),
      m_historyWatcher(new QFutureWatcher<QString>(this)),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(Tasks::isRoot() ? QStringLiteral("Task Scheduler (root)") : QStringLiteral("Task Scheduler"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("chronometer"), Lcp::themedIcon("view-calendar", QStyle::SP_FileDialogDetailedView)));
    m_proxy->setSourceModel(m_model);

    createActions();
    createWidgets();
    createMenus();
    createToolBar();

    connect(m_loader, &QFutureWatcher<Tasks::Listing>::finished, this, &MainWindow::onLoaded);
    connect(m_historyWatcher, &QFutureWatcher<QString>::finished, this, [this] {
        const Task *t = currentTask();
        if (t && t->id == m_historyFor) {
            m_history->setPlainText(m_historyWatcher->result());
            m_history->moveCursor(QTextCursor::End);
        } else {
            // Another task was selected while this one loaded: load that.
            m_historyFor.clear();
            updateDetails();
        }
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

    // Next and last runs move on; keep them current without a click.
    auto *timer = new QTimer(this);
    timer->setInterval(30000);
    connect(timer, &QTimer::timeout, this, [this] {
        if (!m_busy && isActiveWindow())
            refresh();
    });
    timer->start();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_splitter->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
    m_vsplitter->restoreState(settings.value(QStringLiteral("window/vsplitter")).toByteArray());
    m_table->horizontalHeader()->restoreState(settings.value(QStringLiteral("window/columns")).toByteArray());

    rebuildLibrary();
    updateActions();
    refresh();
}

MainWindow::~MainWindow()
{
    for (QFutureWatcherBase *w : {static_cast<QFutureWatcherBase *>(m_loader), static_cast<QFutureWatcherBase *>(m_historyWatcher)}) {
        if (w->isRunning())
            w->waitForFinished();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/splitter"), m_splitter->saveState());
    settings.setValue(QStringLiteral("window/vsplitter"), m_vsplitter->saveState());
    settings.setValue(QStringLiteral("window/columns"), m_table->horizontalHeader()->saveState());
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_createAction = new QAction(Lcp::themedIcon("list-add", QStyle::SP_FileDialogNewFolder), QStringLiteral("&Create Task…"), this);
    m_createAction->setShortcut(QKeySequence::New);
    connect(m_createAction, &QAction::triggered, this, &MainWindow::createTask);
    m_runAction = new QAction(Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay), QStringLiteral("&Run"), this);
    m_runAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(m_runAction, &QAction::triggered, this, &MainWindow::runTask);
    m_toggleAction = new QAction(Lcp::themedIcon("media-playback-pause", QStyle::SP_MediaPause), QStringLiteral("&Disable"), this);
    connect(m_toggleAction, &QAction::triggered, this, &MainWindow::toggleTask);
    m_editAction = new QAction(Lcp::themedIcon("document-properties", QStyle::SP_FileDialogDetailedView), QStringLiteral("&Properties"), this);
    m_editAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    connect(m_editAction, &QAction::triggered, this, &MainWindow::editTask);
    m_deleteAction = new QAction(Lcp::themedIcon("edit-delete", QStyle::SP_TrashIcon), QStringLiteral("De&lete"), this);
    m_deleteAction->setShortcut(QKeySequence::Delete);
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteTask);
    m_refreshAction = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Re&fresh"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refresh);
    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, m_rootRestart, [this] { m_rootRestart->start(); });
}

void MainWindow::createWidgets()
{
    m_library = new QTreeWidget(this);
    m_library->setHeaderHidden(true);
    connect(m_library, &QTreeWidget::currentItemChanged, this, &MainWindow::onNodeChanged);

    m_table = new QTableView(this);
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(TaskModel::NameColumn, Qt::AscendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 8);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->resizeSection(TaskModel::NameColumn, 220);
    m_table->horizontalHeader()->resizeSection(TaskModel::StatusColumn, 80);
    m_table->horizontalHeader()->resizeSection(TaskModel::TriggerColumn, 280);
    m_table->horizontalHeader()->resizeSection(TaskModel::NextColumn, 130);
    m_table->horizontalHeader()->resizeSection(TaskModel::LastColumn, 130);
    m_table->horizontalHeader()->resizeSection(TaskModel::ResultColumn, 130);
    m_table->horizontalHeader()->resizeSection(TaskModel::ActionColumn, 300);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::onCurrentChanged);
    connect(m_table, &QTableView::doubleClicked, this, &MainWindow::editTask);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::showContextMenu);

    m_general = new QTextBrowser(this);
    m_triggers = new QTextBrowser(this);
    m_action = new QTextBrowser(this);
    m_history = new QPlainTextEdit(this);
    m_history->setReadOnly(true);
    m_history->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_history->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_details = new QTabWidget(this);
    m_details->addTab(m_general, QStringLiteral("General"));
    m_details->addTab(m_triggers, QStringLiteral("Triggers"));
    m_details->addTab(m_action, QStringLiteral("Action"));
    m_details->addTab(m_history, QStringLiteral("History"));
    connect(m_details, &QTabWidget::currentChanged, this, &MainWindow::updateDetails);

    m_banner = new Lcp::InfoBanner(this, Lcp::InfoBanner::Kind::Info);
    m_banner->setText(QStringLiteral("<b>Your own tasks</b> can be changed here. The system's cron jobs, "
                                                 "scripts and other users' crontabs need root; system timers ask "
                                                 "for the password when switched on or off."));
    m_banner->setRootRestart(m_rootRestart);
    m_banner->setVisible(!Tasks::isRoot());

    m_vsplitter = new QSplitter(Qt::Vertical, this);
    m_vsplitter->addWidget(m_table);
    m_vsplitter->addWidget(m_details);
    m_vsplitter->setStretchFactor(0, 3);
    m_vsplitter->setStretchFactor(1, 2);

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    rightLayout->addWidget(m_banner);
    rightLayout->addWidget(m_vsplitter, 1);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->addWidget(m_library);
    m_splitter->addWidget(right);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({260, 1100});
    setCentralWidget(m_splitter);

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    resize(1360, 820);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *action = menuBar()->addMenu(QStringLiteral("&Action"));
    action->addAction(m_createAction);
    action->addSeparator();
    action->addAction(m_runAction);
    action->addAction(m_toggleAction);
    action->addAction(m_deleteAction);
    action->addSeparator();
    action->addAction(m_editAction);
    action->addAction(m_refreshAction);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    QAction *find = view->addAction(QStringLiteral("&Find…"), this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    find->setShortcut(QKeySequence::Find);

    Lcp::addHelpMenu(this, QStringLiteral("Task Scheduler"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_createAction);
    bar->addSeparator();
    bar->addAction(m_runAction);
    bar->addAction(m_toggleAction);
    bar->addAction(m_editAction);
    bar->addAction(m_deleteAction);
    bar->addSeparator();
    bar->addAction(m_refreshAction);
    bar->addSeparator();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Find task…  (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(240);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setSearchText(text);
        updateStatus();
    });
    bar->addWidget(m_search);
}

// ---------------------------------------------------------------- library

void MainWindow::rebuildLibrary()
{
    const QString current = m_library->currentItem() ? m_library->currentItem()->data(0, LibraryRole).toString()
                                                     : QString();
    const QSignalBlocker block(m_library);
    m_library->clear();
    const auto node = [](QTreeWidgetItem *parent, const QString &text, const QString &library, const QIcon &icon) {
        auto *i = new QTreeWidgetItem(parent, {text});
        i->setData(0, LibraryRole, library);
        i->setIcon(0, icon);
        return i;
    };
    const QIcon folder = Lcp::themedIcon("folder", QStyle::SP_DirIcon);
    auto *root = new QTreeWidgetItem(m_library, {QStringLiteral("Task Scheduler Library")});
    root->setData(0, LibraryRole, QString());
    root->setIcon(0, QIcon::fromTheme(QStringLiteral("chronometer"), folder));

    const bool isRoot = Tasks::isRoot();
    auto *timers = node(root, QStringLiteral("systemd Timers"), QStringLiteral("timers-"), folder);
    node(timers, QStringLiteral("System"), QLatin1String(Tasks::kTimersSystem), Lcp::themedIcon("computer", QStyle::SP_ComputerIcon));
    if (!isRoot)
        node(timers, QStringLiteral("Mine"), QLatin1String(Tasks::kTimersUser), Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon));
    auto *cron = node(root, QStringLiteral("Cron"), QStringLiteral("cron-"), folder);
    node(cron, isRoot ? QStringLiteral("root's crontab") : QStringLiteral("My crontab"), QLatin1String(Tasks::kCronMine),
         Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon));
    node(cron, QStringLiteral("System (/etc/crontab, cron.d)"), QLatin1String(Tasks::kCronSystem), Lcp::themedIcon("computer", QStyle::SP_ComputerIcon));
    if (isRoot && !m_listing.otherCronUsers.isEmpty()) {
        auto *users = node(cron, QStringLiteral("Other users"), QLatin1String(Tasks::kCronUsers), folder);
        for (const QString &u : m_listing.otherCronUsers)
            node(users, u, QLatin1String(Tasks::kCronUsers) + u, Lcp::themedIcon("user-identity", QStyle::SP_DirHomeIcon));
    }
    auto *periodic = node(root, QStringLiteral("Periodic Scripts"), QLatin1String(Tasks::kPeriodic), folder);
    for (const char *p : {"hourly", "daily", "weekly", "monthly"})
        node(periodic, QStringLiteral("cron.%1").arg(QLatin1String(p)), QLatin1String(Tasks::kPeriodic) + QLatin1String(p), folder);
    node(root, QStringLiteral("anacron"), QLatin1String(Tasks::kAnacron), Lcp::themedIcon("view-calendar-day", QStyle::SP_FileDialogInfoView));

    m_library->expandAll();
    // Counts on each node.
    std::function<void(QTreeWidgetItem *)> count = [&](QTreeWidgetItem *item) {
        const QString lib = item->data(0, LibraryRole).toString();
        int n = 0;
        for (const Task &t : m_listing.tasks)
            n += lib.isEmpty() || t.library == lib || t.library.startsWith(lib);
        item->setText(0, item->text(0) + QStringLiteral(" (%1)").arg(n));
        for (int i = 0; i < item->childCount(); ++i)
            count(item->child(i));
    };
    count(root);

    QTreeWidgetItem *select = root;
    for (QTreeWidgetItemIterator it(m_library); *it; ++it) {
        if ((*it)->data(0, LibraryRole).toString() == current)
            select = *it;
    }
    m_library->setCurrentItem(select);
    m_proxy->setLibrary(select->data(0, LibraryRole).toString());
}

void MainWindow::onNodeChanged()
{
    QTreeWidgetItem *item = m_library->currentItem();
    m_proxy->setLibrary(item ? item->data(0, LibraryRole).toString() : QString());
    if (m_proxy->rowCount() > 0 && !m_table->currentIndex().isValid())
        m_table->setCurrentIndex(m_proxy->index(0, 0));
    updateActions();
    updateDetails();
    updateStatus();
}

// ---------------------------------------------------------------- loading

void MainWindow::refresh()
{
    if (m_loader->isRunning())
        return;
    if (m_select.isEmpty() && currentTask())
        m_select = currentTask()->id;
    m_loader->setFuture(QtConcurrent::run([] { return Tasks::load(); }));
}

void MainWindow::onLoaded()
{
    m_listing = m_loader->result();
    m_model->setTasks(m_listing.tasks);
    m_historyFor.clear(); // a new run may have been logged
    rebuildLibrary();
    const QString select = m_select;
    m_select.clear();
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        if (m_proxy->index(r, 0).data(TaskModel::IdRole).toString() == select) {
            m_table->setCurrentIndex(m_proxy->index(r, 0));
            break;
        }
    }
    if (!m_table->currentIndex().isValid() && m_proxy->rowCount() > 0)
        m_table->setCurrentIndex(m_proxy->index(0, 0));
    if (!m_listing.errors.isEmpty())
        statusBar()->showMessage(m_listing.errors.join(QStringLiteral("; ")), 8000);
    updateActions();
    updateDetails();
    updateStatus();
}

const Task *MainWindow::currentTask() const
{
    const QModelIndex idx = m_table->currentIndex();
    return idx.isValid() ? m_model->find(idx.siblingAtColumn(0).data(TaskModel::IdRole).toString()) : nullptr;
}

void MainWindow::onCurrentChanged()
{
    updateActions();
    updateDetails();
}

void MainWindow::updateActions()
{
    const Task *t = currentTask();
    const bool idle = !m_busy;
    // A user can switch a system timer on or off: systemctl asks polkit.
    m_runAction->setEnabled(idle && t && t->canRun);
    m_toggleAction->setEnabled(idle && t && t->canToggle);
    m_toggleAction->setText(t && !t->enabled ? QStringLiteral("&Enable") : QStringLiteral("&Disable"));
    m_toggleAction->setIcon(t && !t->enabled ? Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay)
                                             : Lcp::themedIcon("media-playback-pause", QStyle::SP_MediaPause));
    m_editAction->setEnabled(t);
    m_deleteAction->setEnabled(idle && t && t->canDelete);
    m_createAction->setEnabled(idle);
}

void MainWindow::updateDetails()
{
    const Task *t = currentTask();
    if (!t) {
        for (QTextBrowser *b : {m_general, m_triggers, m_action})
            b->setHtml(QStringLiteral("<p style='color:gray'>Select a task.</p>"));
        m_history->clear();
        return;
    }
    static const char *const kinds[] = {"systemd timer", "crontab entry", "periodic script (run-parts)", "anacron job"};
    QString what = QLatin1String(kinds[int(t->kind)]);
    if (t->kind == Task::Kind::Timer)
        what += t->timer.ours ? QStringLiteral(", created here") : QStringLiteral(", from a package");
    QString limits;
    if (!t->canEdit && t->kind == Task::Kind::Timer && !t->timer.ours)
        limits = QStringLiteral("A package's timer is switched on or off here, not rewritten "
                                "(systemctl edit %1 changes it for good).").arg(t->timer.unit);
    else if (!t->canEdit && t->kind == Task::Kind::CronEntry)
        limits = QStringLiteral("Changing this needs root: File → Restart as root.");
    m_general->setHtml(QStringLiteral("<h3>%1</h3><table>%2%3%4%5%6%7</table>%8")
                           .arg(esc(t->name), row(QStringLiteral("Description"), t->description),
                                row(QStringLiteral("Kind"), what),
                                row(QStringLiteral("Status"), t->running ? QStringLiteral("Running")
                                                              : t->enabled ? QStringLiteral("Ready (enabled)")
                                                                           : QStringLiteral("Disabled")),
                                row(QStringLiteral("Runs as"), t->runAs), row(QStringLiteral("Defined in"), t->source),
                                row(QStringLiteral("Last result"), t->lastResult),
                                limits.isEmpty() ? QString() : QStringLiteral("<p style='color:gray'>%1</p>").arg(esc(limits))));

    QString runs;
    if (t->kind == Task::Kind::CronEntry && t->enabled) {
        CronSchedule s;
        if (s.parse(t->schedule)) {
            for (const QDateTime &d : s.nextRuns(QDateTime::currentDateTime(), 5))
                runs += esc(d.toString(QStringLiteral("ddd yyyy-MM-dd HH:mm"))) + QStringLiteral("<br>");
        }
    } else if (t->next.isValid()) {
        runs = esc(t->next.toString(QStringLiteral("ddd yyyy-MM-dd HH:mm")));
    }
    m_triggers->setHtml(QStringLiteral("<h3>%1</h3><table>%2%3%4</table>%5")
                            .arg(esc(t->trigger), row(QStringLiteral("Expression"), t->schedule),
                                 row(QStringLiteral("Last run"), t->last.isValid() ? t->last.toString(QStringLiteral("ddd yyyy-MM-dd HH:mm")) : QString()),
                                 t->kind == Task::Kind::Timer && t->timer.persistent ? row(QStringLiteral("Missed runs"), QStringLiteral("caught up at the next start (Persistent)")) : QString(),
                                 runs.isEmpty() ? QString() : QStringLiteral("<p><b>Next runs</b><br>%1</p>").arg(runs)));
    m_action->setHtml(QStringLiteral("<p><b>Start a program</b></p><pre style='white-space:pre-wrap'>%1</pre>%2")
                          .arg(esc(t->command),
                               t->kind == Task::Kind::Timer
                                   ? QStringLiteral("<p style='color:gray'>Through %1</p>").arg(esc(t->timer.service))
                                   : QStringLiteral("<p style='color:gray'>Run by /bin/sh, as cron runs it.</p>")));

    // The journal on demand, off the GUI thread.
    if (m_details->currentWidget() == m_history && m_historyFor != t->id && !m_historyWatcher->isRunning()) {
        m_historyFor = t->id;
        m_history->setPlainText(QStringLiteral("Loading…"));
        const Task copy = *t;
        m_historyWatcher->setFuture(QtConcurrent::run([copy] { return Tasks::history(copy); }));
    } else if (m_details->currentWidget() == m_history && m_historyFor != t->id) {
        m_history->setPlainText(QStringLiteral("Loading…")); // picked up when the running load finishes
    }
}

void MainWindow::updateStatus()
{
    int enabled = 0;
    for (const Task &t : m_listing.tasks)
        enabled += t.enabled;
    QString text = QStringLiteral("%1 tasks, %2 enabled — %3 shown").arg(m_listing.tasks.size()).arg(enabled).arg(m_proxy->rowCount());
    if (m_busy)
        text += QStringLiteral("  ●  working…");
    m_statusLabel->setText(text);
}

// ---------------------------------------------------------------- changes

void MainWindow::runOp(const QString &what, std::function<QString(QString *)> op,
                       std::function<void(const QString &, const QString &)> done)
{
    m_busy = true;
    updateActions();
    updateStatus();
    statusBar()->showMessage(what + QStringLiteral("…"));
    struct Result
    {
        QString error, output;
    };
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, what, done] {
        const Result r = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        if (done)
            done(r.error, r.output);
        else if (!r.error.isEmpty())
            QMessageBox::warning(this, QStringLiteral("Task Scheduler"), QStringLiteral("%1 failed:\n\n%2").arg(what, r.error));
        else
            statusBar()->showMessage(what + QStringLiteral(": done"), 4000);
        refresh();
    });
    watcher->setFuture(QtConcurrent::run([op] {
        Result r;
        r.error = op(&r.output);
        return r;
    }));
}

void MainWindow::createTask()
{
    TaskDialog dialog(nullptr, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Tasks::Spec spec = dialog.spec();
    runOp(QStringLiteral("Creating %1").arg(spec.name), [spec](QString *) { return Tasks::save(spec, nullptr); });
}

void MainWindow::editTask()
{
    const Task *t = currentTask();
    if (!t)
        return;
    if (!t->canEdit) {
        // Read-only details are on the tabs below; say why it cannot change.
        m_details->setCurrentWidget(m_general);
        statusBar()->showMessage(t->kind == Task::Kind::Timer && !t->timer.ours
                                     ? QStringLiteral("A package's timer: switch it on or off, or change it with systemctl edit.")
                                     : QStringLiteral("This task cannot be changed here%1.")
                                           .arg(Tasks::isRoot() ? QString() : QStringLiteral(" without root")),
                                 6000);
        return;
    }
    const Task copy = *t;
    TaskDialog dialog(&copy, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Tasks::Spec spec = dialog.spec();
    runOp(QStringLiteral("Saving %1").arg(spec.name), [spec, copy](QString *) { return Tasks::save(spec, &copy); });
}

void MainWindow::runTask()
{
    const Task *t = currentTask();
    if (!t || !t->canRun)
        return;
    const Task copy = *t;
    runOp(QStringLiteral("Running %1").arg(copy.name), [copy](QString *out) { return Tasks::runNow(copy, out); },
          [this, copy](const QString &error, const QString &output) {
              if (copy.kind == Task::Kind::Timer) {
                  if (!error.isEmpty())
                      QMessageBox::warning(this, QStringLiteral("Run"), error);
                  else
                      statusBar()->showMessage(QStringLiteral("%1 started; its result shows under Last Run Result.").arg(copy.name), 6000);
                  return;
              }
              // What the command printed, as a terminal would have shown it.
              QDialog box(this);
              box.setWindowTitle(QStringLiteral("%1 — %2").arg(copy.name, error.isEmpty() ? QStringLiteral("finished") : error));
              auto *text = new QPlainTextEdit(output.isEmpty() ? QStringLiteral("(no output)") : output, &box);
              text->setReadOnly(true);
              text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
              auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &box);
              connect(buttons, &QDialogButtonBox::rejected, &box, &QDialog::reject);
              auto *layout = new QVBoxLayout(&box);
              layout->addWidget(new QLabel(error.isEmpty() ? QStringLiteral("It finished without error.")
                                                           : QStringLiteral("<b>%1</b>").arg(error.toHtmlEscaped()),
                                           &box));
              layout->addWidget(text);
              layout->addWidget(buttons);
              box.resize(720, 420);
              box.exec();
          });
}

void MainWindow::toggleTask()
{
    const Task *t = currentTask();
    if (!t || !t->canToggle)
        return;
    const Task copy = *t;
    const bool enable = !copy.enabled;
    runOp(QStringLiteral("%1 %2").arg(enable ? QStringLiteral("Enabling") : QStringLiteral("Disabling"), copy.name),
          [copy, enable](QString *) { return Tasks::setEnabled(copy, enable); });
}

void MainWindow::deleteTask()
{
    const Task *t = currentTask();
    if (!t || !t->canDelete)
        return;
    if (QMessageBox::question(this, QStringLiteral("Delete Task"),
                              QStringLiteral("Delete the task \"%1\"?\n\n%2").arg(t->name, t->command))
        != QMessageBox::Yes)
        return;
    const Task copy = *t;
    runOp(QStringLiteral("Deleting %1").arg(copy.name), [copy](QString *) { return Tasks::remove(copy); });
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (idx.isValid())
        m_table->setCurrentIndex(idx);
    QMenu menu(this);
    menu.addAction(m_runAction);
    menu.addAction(m_toggleAction);
    menu.addAction(m_deleteAction);
    menu.addSeparator();
    menu.addAction(m_createAction);
    menu.addAction(m_refreshAction);
    menu.addAction(m_editAction);
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Task Scheduler"),
        QStringLiteral("<h3>Task Scheduler for Linux</h3>"
                       "<p>A Windows Task Scheduler work-alike for everything Linux runs on a schedule: systemd "
                       "timers, crontabs (yours, root's, /etc/crontab, /etc/cron.d, other users'), the scripts in "
                       "/etc/cron.{hourly,daily,weekly,monthly}, and anacron's jobs.</p>"
                       "<p>New tasks are cron jobs (a line in a crontab) or systemd timers (a .timer with its "
                       ".service, marked as created here). A package's timer or script is only switched on or off, "
                       "never rewritten. Cron schedules are read and described by this program; timer calendars "
                       "by systemd-analyze.</p>"
                       "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
}
