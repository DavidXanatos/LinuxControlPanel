#include "ui/MainWindow.h"

#include "core/LogFiles.h"
#include "model/EventModel.h"
#include "ui/DetailsPane.h"
#include "ui/FilterDialog.h"
#include "lcp/RootRestart.h"
#include "lcp/AppShell.h"
#include "lcp/InfoBanner.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <unistd.h>

#include <algorithm>

namespace {

constexpr int kPageSize = 1000;
constexpr qint64 kFileTailBytes = 8 * 1024 * 1024;

constexpr int KindRole = Qt::UserRole;
constexpr int QueryRole = Qt::UserRole + 1;
constexpr int PathRole = Qt::UserRole + 2;
constexpr int NameRole = Qt::UserRole + 3;

JournalQuery viewOf(const QList<QStringList> &alternatives, const QString &boot = QString())
{
    JournalQuery q;
    q.alternatives = alternatives;
    q.bootId = boot;
    return q;
}

// One event as a line of text: what Copy and the text export write.
QString lineFor(const JournalEntry &e)
{
    return QStringLiteral("%1  %2  %3%4: %5")
        .arg(e.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
             JournalEntry::levelName(e.level()).leftJustified(11), e.source,
             e.pid.isEmpty() ? QString() : QStringLiteral("[%1]").arg(e.pid), e.message);
}

QString csvField(QString s)
{
    s.replace(u'"', QStringLiteral("\"\""));
    return u'"' + s + u'"';
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_model(new EventModel(this)),
      m_pageWatcher(new QFutureWatcher<Journal::Page>(this)),
      m_follower(new JournalFollower(this)),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(::geteuid() == 0 ? QStringLiteral("Event Viewer (root)") : QStringLiteral("Event Viewer"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("utilities-log-viewer"),
                                   QIcon::fromTheme(QStringLiteral("text-x-log"),
                                                    Lcp::themedIcon("dialog-information", QStyle::SP_FileDialogDetailedView))));

    createActions();
    createWidgets();
    createMenus();
    createToolBar();
    buildNavigation();

    connect(m_pageWatcher, &QFutureWatcher<Journal::Page>::finished, this, &MainWindow::onPageLoaded);
    connect(m_follower, &JournalFollower::entriesArrived, this, &MainWindow::onFollowedEntries);
    connect(m_follower, &JournalFollower::failed, this, [this](const QString &why) {
        m_followAction->setChecked(false);
        statusBar()->showMessage(QStringLiteral("Follow stopped: %1").arg(why), 8000);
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
    m_mainSplitter->restoreState(settings.value(QStringLiteral("window/mainSplitter")).toByteArray());
    m_eventSplitter->restoreState(settings.value(QStringLiteral("window/eventSplitter")).toByteArray());
    m_table->horizontalHeader()->restoreState(settings.value(QStringLiteral("window/columns")).toByteArray());
    if (settings.contains(QStringLiteral("window/details")))
        m_detailsPaneAction->setChecked(settings.value(QStringLiteral("window/details")).toBool());

    updateAccessBanner();
    m_nav->setCurrentItem(m_allNode); // loads "All Events"
}

MainWindow::~MainWindow()
{
    m_follower->stop();
    if (m_pageWatcher->isRunning())
        m_pageWatcher->waitForFinished();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/mainSplitter"), m_mainSplitter->saveState());
    settings.setValue(QStringLiteral("window/eventSplitter"), m_eventSplitter->saveState());
    settings.setValue(QStringLiteral("window/columns"), m_table->horizontalHeader()->saveState());
    settings.setValue(QStringLiteral("window/details"), m_detailsPaneAction->isChecked());
    m_follower->stop();
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_refreshAction = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("&Refresh"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::reload);

    m_followAction = new QAction(Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay), QStringLiteral("&Follow"), this);
    m_followAction->setCheckable(true);
    m_followAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_followAction->setStatusTip(QStringLiteral("Show new events as they are written"));
    connect(m_followAction, &QAction::toggled, this, &MainWindow::setFollowing);

    m_olderAction = new QAction(Lcp::themedIcon("go-down", QStyle::SP_ArrowDown), QStringLiteral("Load &older events"), this);
    m_olderAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Down));
    connect(m_olderAction, &QAction::triggered, this, &MainWindow::loadOlder);

    m_filterAction = new QAction(Lcp::themedIcon("view-filter", QStyle::SP_FileDialogContentsView),
                                 QStringLiteral("&Filter Current Log…"), this);
    m_filterAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    connect(m_filterAction, &QAction::triggered, this, &MainWindow::editFilter);

    m_clearFilterAction = new QAction(Lcp::themedIcon("edit-clear", QStyle::SP_DialogResetButton), QStringLiteral("&Clear Filter"), this);
    connect(m_clearFilterAction, &QAction::triggered, this, &MainWindow::clearFilter);

    m_saveViewAction = new QAction(Lcp::themedIcon("document-save-as", QStyle::SP_DialogSaveButton),
                                   QStringLiteral("&Save Filter as Custom View…"), this);
    connect(m_saveViewAction, &QAction::triggered, this, &MainWindow::saveAsCustomView);

    m_deleteViewAction = new QAction(Lcp::themedIcon("edit-delete", QStyle::SP_TrashIcon), QStringLiteral("&Delete Custom View"), this);
    connect(m_deleteViewAction, &QAction::triggered, this, &MainWindow::deleteCustomView);

    m_exportAction = new QAction(Lcp::themedIcon("document-save", QStyle::SP_DialogSaveButton),
                                 QStringLiteral("&Save Events As…"), this);
    m_exportAction->setShortcut(QKeySequence::Save);
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportEvents);

    m_copyAction = new QAction(Lcp::themedIcon("edit-copy", QStyle::SP_FileIcon), QStringLiteral("&Copy"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copySelection);

    m_copyDetailsAction = new QAction(QStringLiteral("Copy &Details (all fields)"), this);
    m_copyDetailsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(m_copyDetailsAction, &QAction::triggered, this, &MainWindow::copyDetails);

    m_detailsPaneAction = new QAction(QStringLiteral("&Details Pane"), this);
    m_detailsPaneAction->setCheckable(true);
    m_detailsPaneAction->setChecked(true);

    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setStatusTip(
        QStringLiteral("Open Event Viewer again with root rights -- every user's and the system's events -- and "
                       "close this window"));
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, this, &MainWindow::restartAsRoot);
}

void MainWindow::createWidgets()
{
    m_nav = new QTreeWidget(this);
    m_nav->setHeaderHidden(true);
    m_nav->setUniformRowHeights(true);
    m_nav->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_nav, &QTreeWidget::currentItemChanged, this, &MainWindow::onNodeChanged);
    connect(m_nav, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_nav->itemAt(pos);
        if (!item || item->data(0, KindRole).toInt() != KindCustomView)
            return;
        m_nav->setCurrentItem(item);
        QMenu menu(this);
        menu.addAction(m_deleteViewAction);
        menu.exec(m_nav->viewport()->mapToGlobal(pos));
    });

    // The access banner: what this user cannot see, and the way to see it.
    m_banner = new Lcp::InfoBanner(this, Lcp::InfoBanner::Kind::Warning);
    m_banner->setRootRestart(m_rootRestart, [this] { restartAsRoot(); });

    // The events: table, details below.
    m_table = new QTableView(this);
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setShowGrid(false);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 6);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->resizeSection(EventModel::LevelColumn, 110);
    m_table->horizontalHeader()->resizeSection(EventModel::TimeColumn, 150);
    m_table->horizontalHeader()->resizeSection(EventModel::SourceColumn, 150);
    m_table->horizontalHeader()->resizeSection(EventModel::PidColumn, 60);
    m_table->horizontalHeader()->resizeSection(EventModel::UnitColumn, 180);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::onCurrentEventChanged);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::showTableContextMenu);
    // Older events load when the end comes into view, as a long list scrolls.
    connect(m_table->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (value >= m_table->verticalScrollBar()->maximum() - 3 && m_moreAvailable && !m_loading)
            loadOlder();
    });

    m_details = new DetailsPane(this);
    m_eventSplitter = new QSplitter(Qt::Vertical, this);
    m_eventSplitter->addWidget(m_table);
    m_eventSplitter->addWidget(m_details);
    m_eventSplitter->setStretchFactor(0, 3);
    m_eventSplitter->setStretchFactor(1, 2);
    connect(m_detailsPaneAction, &QAction::toggled, m_details, &QWidget::setVisible);

    // A Log Files node: the file itself.
    auto *filePage = new QWidget(this);
    m_fileHeader = new QLabel(filePage);
    m_fileHeader->setWordWrap(true);
    m_fileView = new QPlainTextEdit(filePage);
    m_fileView->setReadOnly(true);
    m_fileView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_fileView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *fileLayout = new QVBoxLayout(filePage);
    fileLayout->setContentsMargins(0, 0, 0, 0);
    fileLayout->addWidget(m_fileHeader);
    fileLayout->addWidget(m_fileView);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_eventSplitter);
    m_stack->addWidget(filePage);

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    rightLayout->addWidget(m_banner);
    rightLayout->addWidget(m_stack, 1);

    m_mainSplitter = new QSplitter(Qt::Horizontal, this);
    m_mainSplitter->addWidget(m_nav);
    m_mainSplitter->addWidget(right);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setSizes({260, 900});
    setCentralWidget(m_mainSplitter);

    m_statusLabel = new QLabel(this);
    m_filterLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_filterLabel);
    resize(1280, 820);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_exportAction);
    file->addSeparator();
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *action = menuBar()->addMenu(QStringLiteral("&Action"));
    action->addAction(m_refreshAction);
    action->addAction(m_followAction);
    action->addAction(m_olderAction);
    action->addSeparator();
    action->addAction(m_filterAction);
    action->addAction(m_clearFilterAction);
    action->addAction(m_saveViewAction);
    action->addAction(m_deleteViewAction);
    action->addSeparator();
    action->addAction(m_copyAction);
    action->addAction(m_copyDetailsAction);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(m_detailsPaneAction);
    QAction *find = view->addAction(QStringLiteral("&Find…"), this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    find->setShortcut(QKeySequence::Find);

    Lcp::addHelpMenu(this, QStringLiteral("Event Viewer"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_refreshAction);
    bar->addAction(m_followAction);
    bar->addSeparator();
    bar->addAction(m_filterAction);
    bar->addAction(m_clearFilterAction);
    bar->addSeparator();

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Find in messages…  (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(280);
    bar->addWidget(m_search);
    // Each keystroke would be a new journalctl run: wait for a pause.
    m_searchDelay = new QTimer(this);
    m_searchDelay->setSingleShot(true);
    m_searchDelay->setInterval(450);
    connect(m_search, &QLineEdit::textChanged, m_searchDelay, qOverload<>(&QTimer::start));
    connect(m_searchDelay, &QTimer::timeout, this, [this] {
        m_filter.text = m_search->text();
        reload();
    });
}

// ------------------------------------------------------------- navigation

QTreeWidgetItem *MainWindow::addViewNode(QTreeWidgetItem *parent, const QString &name, const QString &icon,
                                         const JournalQuery &query)
{
    auto *item = new QTreeWidgetItem(parent, {name});
    item->setIcon(0, QIcon::fromTheme(icon, Lcp::themedIcon("text-x-generic", QStyle::SP_FileIcon)));
    item->setData(0, KindRole, KindView);
    item->setData(0, QueryRole, query.filterToMap());
    return item;
}

void MainWindow::buildNavigation()
{
    const QIcon folder = Lcp::themedIcon("folder", QStyle::SP_DirIcon);
    const auto group = [&](const QString &name, const char *icon = nullptr) {
        auto *g = new QTreeWidgetItem(m_nav, {name});
        g->setIcon(0, icon ? QIcon::fromTheme(QLatin1String(icon), folder) : folder);
        g->setData(0, KindRole, KindNone);
        g->setFlags(g->flags() & ~Qt::ItemIsSelectable);
        return g;
    };

    QTreeWidgetItem *system = group(QStringLiteral("System Logs"), "folder-documents");
    m_allNode = addViewNode(system, QStringLiteral("All Events"), QStringLiteral("view-list-details"), JournalQuery());
    JournalQuery errors;
    errors.viewPriorities = {0, 1, 2, 3, 4};
    addViewNode(system, QStringLiteral("Errors and Warnings"), QStringLiteral("dialog-warning"), errors);
    addViewNode(system, QStringLiteral("System"), QStringLiteral("computer"),
                viewOf({{QStringLiteral("_TRANSPORT=kernel")}, {QStringLiteral("_PID=1")}}));
    addViewNode(system, QStringLiteral("Kernel"), QStringLiteral("cpu"), viewOf({{QStringLiteral("_TRANSPORT=kernel")}}));
    addViewNode(system, QStringLiteral("Security"), QStringLiteral("security-high"),
                viewOf({{QStringLiteral("SYSLOG_FACILITY=4"), QStringLiteral("SYSLOG_FACILITY=10")}}));
    system->setExpanded(true);

    m_servicesNode = group(QStringLiteral("Services"), "preferences-system");
    m_appsNode = group(QStringLiteral("Applications"), "applications-other");
    m_bootsNode = group(QStringLiteral("Boots"), "system-reboot");
    m_filesNode = group(QStringLiteral("Log Files"), "folder-text");
    m_customNode = group(QStringLiteral("Custom Views"), "folder-favorites");
    for (QTreeWidgetItem *g : {m_servicesNode, m_appsNode, m_bootsNode})
        new QTreeWidgetItem(g, {QStringLiteral("Loading…")});

    // The classic files: quick to list, so now.
    for (const LogFiles::File &f : LogFiles::list()) {
        auto *item = new QTreeWidgetItem(m_filesNode, {f.name});
        item->setIcon(0, f.readable ? QIcon::fromTheme(QStringLiteral("text-x-log"), Lcp::themedIcon("text-plain", QStyle::SP_FileIcon))
                                    : Lcp::themedIcon("object-locked", QStyle::SP_MessageBoxWarning));
        item->setToolTip(0, QStringLiteral("%1\n%2, modified %3%4")
                                .arg(f.path, QLocale().formattedDataSize(f.size),
                                     f.modified.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                                     f.readable ? QString() : QStringLiteral("\nreadable by root only")));
        item->setData(0, KindRole, KindLogFile);
        item->setData(0, PathRole, f.path);
    }
    if (m_filesNode->childCount() == 0)
        new QTreeWidgetItem(m_filesNode, {QStringLiteral("(none)")});

    fillCustomViews();
    fillDynamicNodes();
}

void MainWindow::fillDynamicNodes()
{
    // Boots, units and program names ask the whole journal: off the GUI thread.
    struct Lists
    {
        QList<Journal::Boot> boots;
        QStringList units, identifiers;
    };
    auto *watcher = new QFutureWatcher<Lists>(this);
    connect(watcher, &QFutureWatcher<Lists>::finished, this, [this, watcher] {
        const Lists lists = watcher->result();
        watcher->deleteLater();
        m_boots = lists.boots;
        m_units = lists.units;
        m_identifiers = lists.identifiers;

        for (QTreeWidgetItem *g : {m_servicesNode, m_appsNode, m_bootsNode})
            qDeleteAll(g->takeChildren());
        for (const Journal::Boot &b : m_boots) {
            const QString name = b.index == 0
                ? QStringLiteral("Current boot (since %1)").arg(b.first.toString(QStringLiteral("yyyy-MM-dd HH:mm")))
                : QStringLiteral("%1 – %2").arg(b.first.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                                                b.last.toString(QStringLiteral("HH:mm")));
            QTreeWidgetItem *item = addViewNode(m_bootsNode, name, QStringLiteral("system-reboot"),
                                                viewOf({}, b.index == 0 ? QStringLiteral("0") : b.id));
            item->setToolTip(0, QStringLiteral("Boot %1\n%2").arg(b.index).arg(b.id));
        }
        for (const QString &u : m_units) {
            QTreeWidgetItem *item = addViewNode(m_servicesNode, u, QStringLiteral("preferences-system"),
                                                viewOf({{QStringLiteral("_SYSTEMD_UNIT=") + u}}));
            item->setToolTip(0, u);
        }
        for (const QString &id : m_identifiers) {
            QTreeWidgetItem *item = addViewNode(m_appsNode, id, QStringLiteral("application-x-executable"),
                                                viewOf({{QStringLiteral("SYSLOG_IDENTIFIER=") + id}}));
            item->setToolTip(0, id);
        }
        for (QTreeWidgetItem *g : {m_servicesNode, m_appsNode, m_bootsNode}) {
            if (g->childCount() == 0)
                new QTreeWidgetItem(g, {QStringLiteral("(none)")});
            g->setText(0, g->text(0).section(QStringLiteral(" ("), 0, 0)
                              + QStringLiteral(" (%1)").arg(g->childCount()));
        }
    });
    watcher->setFuture(QtConcurrent::run([] {
        Lists l;
        l.boots = Journal::boots();
        l.units = Journal::fieldValues(QStringLiteral("_SYSTEMD_UNIT"));
        l.identifiers = Journal::fieldValues(QStringLiteral("SYSLOG_IDENTIFIER"));
        return l;
    }));
}

void MainWindow::fillCustomViews()
{
    qDeleteAll(m_customNode->takeChildren());
    QSettings settings;
    const QVariantMap views = settings.value(QStringLiteral("customViews")).toMap();
    for (auto it = views.cbegin(); it != views.cend(); ++it) {
        auto *item = new QTreeWidgetItem(m_customNode, {it.key()});
        item->setIcon(0, Lcp::themedIcon("view-filter", QStyle::SP_FileDialogContentsView));
        item->setData(0, KindRole, KindCustomView);
        item->setData(0, QueryRole, it.value());
        item->setData(0, NameRole, it.key());
    }
    if (m_customNode->childCount() == 0) {
        auto *hint = new QTreeWidgetItem(m_customNode, {QStringLiteral("(Action → Save Filter as Custom View)")});
        hint->setFlags(Qt::NoItemFlags);
    }
    m_customNode->setExpanded(true);
}

// ----------------------------------------------------------------- loading

JournalQuery MainWindow::effectiveQuery() const
{
    JournalQuery q = m_viewQuery;
    q.priorities = m_filter.priorities;
    q.identifiers = m_filter.identifiers;
    q.units = m_filter.units;
    q.since = m_filter.since;
    q.until = m_filter.until;
    q.text = m_filter.text;
    if (!m_filter.bootId.isEmpty())
        q.bootId = m_filter.bootId; // the filter's boot narrows the view's
    return q;
}

void MainWindow::onNodeChanged()
{
    QTreeWidgetItem *item = m_nav->currentItem();
    const int kind = item ? item->data(0, KindRole).toInt() : KindNone;
    m_deleteViewAction->setEnabled(kind == KindCustomView);
    if (kind == KindLogFile) {
        showLogFile(item->data(0, PathRole).toString());
        return;
    }
    if (kind != KindView && kind != KindCustomView)
        return;
    m_currentFile.clear();
    m_stack->setCurrentIndex(0);
    m_viewQuery = JournalQuery();
    m_viewQuery.filterFromMap(item->data(0, QueryRole).toMap());
    // A custom view IS a filter; any other node starts unfiltered, as a log
    // in Event Viewer does -- except the search box, which stays.
    const QString search = m_filter.text;
    m_filter = JournalQuery();
    if (kind == KindCustomView) {
        m_filter = m_viewQuery;
        m_viewQuery.clearFilter();
        m_viewQuery.bootId.clear();
    }
    if (m_filter.text.isEmpty())
        m_filter.text = search;
    else {
        const QSignalBlocker block(m_search);
        m_search->setText(m_filter.text);
    }
    reload();
}

void MainWindow::reload()
{
    if (!m_currentFile.isEmpty()) {
        showLogFile(m_currentFile);
        return;
    }
    ++m_generation;
    m_model->clear();
    m_details->clearEntry();
    m_moreAvailable = false;
    m_lastError.clear();
    m_loading = true;
    m_pageGeneration = m_generation;
    const JournalQuery q = effectiveQuery();
    m_pageWatcher->setFuture(QtConcurrent::run([q] { return Journal::readPage(q, kPageSize); }));
    if (m_followAction->isChecked())
        m_follower->start(q);
    updateStatus();
}

void MainWindow::loadOlder()
{
    if (m_loading || !m_moreAvailable || !m_currentFile.isEmpty())
        return;
    const QString cursor = m_model->oldestCursor();
    if (cursor.isEmpty())
        return;
    m_loading = true;
    m_pageGeneration = m_generation;
    const JournalQuery q = effectiveQuery();
    m_pageWatcher->setFuture(QtConcurrent::run([q, cursor] { return Journal::readPage(q, kPageSize, cursor); }));
    updateStatus();
}

void MainWindow::onPageLoaded()
{
    const Journal::Page page = m_pageWatcher->result();
    m_loading = false;
    if (m_pageGeneration != m_generation) {
        // A page for a view the user has since left. If a newer request is
        // waiting on the watcher's slot, nothing else to do; reload() starts one.
        updateStatus();
        return;
    }
    m_lastError = page.error;
    m_moreAvailable = page.more;
    const bool first = m_model->rowCount() == 0;
    m_model->appendOlder(page.entries);
    if (first && m_model->rowCount() > 0)
        m_table->selectRow(0);
    updateStatus();
}

void MainWindow::onFollowedEntries(const JournalEntries &entries)
{
    // Keep the user's place: if they scrolled down, the new rows above must
    // not push what they read out of view.
    QScrollBar *bar = m_table->verticalScrollBar();
    const bool atTop = bar->value() == bar->minimum();
    const int before = bar->value();
    m_model->prependNewer(entries);
    if (!atTop)
        bar->setValue(before + int(entries.size()) * m_table->verticalHeader()->defaultSectionSize());
    updateStatus();
}

void MainWindow::setFollowing(bool on)
{
    m_followAction->setIcon(on ? Lcp::themedIcon("media-playback-pause", QStyle::SP_MediaPause)
                               : Lcp::themedIcon("media-playback-start", QStyle::SP_MediaPlay));
    if (on && m_currentFile.isEmpty())
        m_follower->start(effectiveQuery());
    else
        m_follower->stop();
    updateStatus();
}

void MainWindow::showLogFile(const QString &path)
{
    m_follower->stop();
    m_currentFile = path;
    m_stack->setCurrentIndex(1);
    bool truncated = false;
    QString error;
    const QString text = LogFiles::readTail(path, kFileTailBytes, &truncated, &error);
    if (!error.isEmpty()) {
        m_fileHeader->setText(QStringLiteral("<b>%1</b> cannot be read: %2.%3")
                                  .arg(path.toHtmlEscaped(), error.toHtmlEscaped(),
                                       ::geteuid() == 0 ? QString()
                                                        : QStringLiteral(" It is readable by root: File → Restart as root.")));
        m_fileView->clear();
    } else {
        m_fileHeader->setText(QStringLiteral("<b>%1</b>%2")
                                  .arg(path.toHtmlEscaped(),
                                       truncated ? QStringLiteral(" — the last %1 shown")
                                                       .arg(QLocale().formattedDataSize(kFileTailBytes))
                                                 : QString()));
        m_fileView->setPlainText(text);
        m_fileView->moveCursor(QTextCursor::End); // the newest lines, as a log is read
    }
    updateStatus();
}

// ------------------------------------------------------------------ status

void MainWindow::updateAccessBanner()
{
    if (Journal::seesEverything()) {
        m_banner->hide();
        return;
    }
    m_banner->setText(QStringLiteral(
        "<b>Only your own events are shown.</b> The system's and other users' events need root, or membership "
        "in the <i>systemd-journal</i> group (<code>sudo usermod -aG systemd-journal %1</code>, then log in "
        "again).").arg(QString::fromLocal8Bit(qgetenv("USER")).toHtmlEscaped()));
    m_banner->show();
}

void MainWindow::updateStatus()
{
    // Follow, the filter, search and saving belong to the journal; a log file
    // is read as it is.
    const bool journal = m_currentFile.isEmpty();
    for (QAction *a : {m_followAction, m_filterAction, m_saveViewAction, m_exportAction, m_copyDetailsAction})
        a->setEnabled(journal);
    m_search->setEnabled(journal);
    if (!journal) {
        m_clearFilterAction->setEnabled(false);
        m_olderAction->setEnabled(false);
    }

    if (!m_currentFile.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("%1 lines").arg(QLocale().toString(m_fileView->blockCount())));
        m_filterLabel->clear();
        return;
    }
    QString text;
    const int n = m_model->rowCount();
    if (!m_lastError.isEmpty())
        text = QStringLiteral("journalctl: %1").arg(m_lastError);
    else if (n == 0 && m_loading)
        text = QStringLiteral("Loading…");
    else if (n == 0)
        text = QStringLiteral("No events.");
    else {
        const JournalEntry &newest = m_model->entry(0);
        const JournalEntry &oldest = m_model->entry(n - 1);
        text = QStringLiteral("%1 events, %2 … %3")
                   .arg(QLocale().toString(n),
                        oldest.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                        newest.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        if (m_loading)
            text += QStringLiteral(" — loading older…");
        else if (m_moreAvailable)
            text += QStringLiteral(" — scroll down for older");
        if (n >= EventModel::kMaxEntries)
            text += QStringLiteral(" (limit reached: narrow the view with a filter)");
    }
    if (m_follower->isRunning())
        text += QStringLiteral("  ●  following");
    m_statusLabel->setText(text);

    const JournalQuery q = effectiveQuery();
    m_filterLabel->setText(q.hasFilter() ? QStringLiteral("Filtered") : QString());
    m_clearFilterAction->setEnabled(m_filter.hasFilter() || !m_filter.bootId.isEmpty());
    m_saveViewAction->setEnabled(true);
    m_olderAction->setEnabled(m_moreAvailable && !m_loading);
}

// ----------------------------------------------------------------- filters

void MainWindow::editFilter()
{
    if (!m_currentFile.isEmpty())
        return;
    FilterDialog dialog(effectiveQuery(), m_identifiers, m_units, m_boots, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const JournalQuery chosen = dialog.result(effectiveQuery());
    m_filter.priorities = chosen.priorities;
    m_filter.identifiers = chosen.identifiers;
    m_filter.units = chosen.units;
    m_filter.since = chosen.since;
    m_filter.until = chosen.until;
    m_filter.text = chosen.text;
    m_filter.bootId = chosen.bootId == m_viewQuery.bootId ? QString() : chosen.bootId;
    {
        const QSignalBlocker block(m_search);
        m_search->setText(m_filter.text);
    }
    reload();
}

void MainWindow::clearFilter()
{
    m_filter = JournalQuery();
    {
        const QSignalBlocker block(m_search);
        m_search->clear();
    }
    reload();
}

void MainWindow::showOnly(const JournalQuery &extra)
{
    m_filter.identifiers = extra.identifiers;
    m_filter.units = extra.units;
    if (!extra.bootId.isEmpty())
        m_filter.bootId = extra.bootId;
    reload();
}

void MainWindow::saveAsCustomView()
{
    bool ok = false;
    QTreeWidgetItem *item = m_nav->currentItem();
    const QString suggestion = item ? item->text(0) + QStringLiteral(" (filtered)") : QString();
    const QString name = QInputDialog::getText(this, QStringLiteral("Save Filter as Custom View"),
                                               QStringLiteral("Name:"), QLineEdit::Normal, suggestion, &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    QSettings settings;
    QVariantMap views = settings.value(QStringLiteral("customViews")).toMap();
    if (views.contains(name)
        && QMessageBox::question(this, QStringLiteral("Save Filter as Custom View"),
                                 QStringLiteral("A custom view named \"%1\" exists. Replace it?").arg(name))
               != QMessageBox::Yes)
        return;
    views.insert(name, effectiveQuery().filterToMap());
    settings.setValue(QStringLiteral("customViews"), views);
    fillCustomViews();
    for (int i = 0; i < m_customNode->childCount(); ++i) {
        if (m_customNode->child(i)->data(0, NameRole).toString() == name) {
            const QSignalBlocker block(m_nav); // already showing exactly this
            m_nav->setCurrentItem(m_customNode->child(i));
        }
    }
    statusBar()->showMessage(QStringLiteral("Saved as custom view \"%1\"").arg(name), 5000);
}

void MainWindow::deleteCustomView()
{
    QTreeWidgetItem *item = m_nav->currentItem();
    if (!item || item->data(0, KindRole).toInt() != KindCustomView)
        return;
    const QString name = item->data(0, NameRole).toString();
    if (QMessageBox::question(this, QStringLiteral("Delete Custom View"),
                              QStringLiteral("Delete the custom view \"%1\"?").arg(name))
        != QMessageBox::Yes)
        return;
    QSettings settings;
    QVariantMap views = settings.value(QStringLiteral("customViews")).toMap();
    views.remove(name);
    settings.setValue(QStringLiteral("customViews"), views);
    m_nav->setCurrentItem(m_allNode);
    fillCustomViews();
}

// ------------------------------------------------------------- the events

void MainWindow::onCurrentEventChanged()
{
    const QModelIndex current = m_table->currentIndex();
    if (!current.isValid() || current.row() >= m_model->rowCount()) {
        m_details->clearEntry();
        return;
    }
    m_details->showEntry(m_model->entry(current.row()));
}

void MainWindow::copySelection()
{
    if (!m_currentFile.isEmpty()) {
        m_fileView->copy();
        return;
    }
    QList<int> rows;
    for (const QModelIndex &i : m_table->selectionModel()->selectedRows())
        rows << i.row();
    std::sort(rows.begin(), rows.end());
    QStringList lines;
    for (int r : rows)
        lines << lineFor(m_model->entry(r));
    if (!lines.isEmpty())
        QApplication::clipboard()->setText(lines.join(u'\n'));
}

void MainWindow::copyDetails()
{
    const QModelIndex current = m_table->currentIndex();
    if (!current.isValid())
        return;
    const JournalEntry &e = m_model->entry(current.row());
    QStringList lines;
    for (auto it = e.fields.cbegin(); it != e.fields.cend(); ++it)
        lines << it.key() + u'=' + it.value();
    QApplication::clipboard()->setText(lines.join(u'\n'));
}

void MainWindow::showTableContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_table->indexAt(pos);
    QMenu menu(this);
    menu.addAction(m_copyAction);
    menu.addAction(m_copyDetailsAction);
    if (index.isValid()) {
        const JournalEntry e = m_model->entry(index.row());
        menu.addSeparator();
        if (!e.source.isEmpty() && e.source != QLatin1String("kernel")) {
            menu.addAction(QStringLiteral("Show Only Source \"%1\"").arg(e.source), this, [this, e] {
                JournalQuery q;
                q.identifiers = {e.source};
                showOnly(q);
            });
        }
        if (!e.unit.isEmpty()) {
            menu.addAction(QStringLiteral("Show Only Unit \"%1\"").arg(e.unit), this, [this, e] {
                JournalQuery q;
                q.units = {e.unit};
                showOnly(q);
            });
        }
        if (!e.bootId.isEmpty()) {
            menu.addAction(QStringLiteral("Show Only This Boot"), this, [this, e] {
                JournalQuery q;
                q.bootId = e.bootId;
                showOnly(q);
            });
        }
    }
    menu.addSeparator();
    menu.addAction(m_filterAction);
    menu.addAction(m_clearFilterAction);
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void MainWindow::exportEvents()
{
    if (!m_currentFile.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("A log file is a file already; copy it instead."), 5000);
        return;
    }
    if (m_model->rowCount() == 0)
        return;
    QString filter;
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save Events As"), QStringLiteral("events.txt"),
        QStringLiteral("Text (*.txt);;CSV, for spreadsheets (*.csv);;JSON lines, every field (*.json)"), &filter);
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Save Events As"), file.errorString());
        return;
    }
    const JournalEntries &entries = m_model->entries();
    if (filter.contains(QLatin1String("*.csv")) || path.endsWith(QLatin1String(".csv"))) {
        file.write("Level,Date and Time,Source,PID,Unit,Message\n");
        for (const JournalEntry &e : entries) {
            const QStringList row{csvField(JournalEntry::levelName(e.level())),
                                  csvField(e.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))),
                                  csvField(e.source), csvField(e.pid), csvField(e.unit), csvField(e.message)};
            file.write(row.join(u',').toUtf8() + '\n');
        }
    } else if (filter.contains(QLatin1String("*.json")) || path.endsWith(QLatin1String(".json"))) {
        for (const JournalEntry &e : entries) {
            QJsonObject o;
            for (auto it = e.fields.cbegin(); it != e.fields.cend(); ++it)
                o.insert(it.key(), it.value());
            file.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
        }
    } else {
        for (const JournalEntry &e : entries)
            file.write(lineFor(e).toUtf8() + '\n');
    }
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save Events As"), file.errorString());
        return;
    }
    statusBar()->showMessage(QStringLiteral("%1 events saved to %2").arg(entries.size()).arg(path), 6000);
}

// -------------------------------------------------------------------- misc

void MainWindow::restartAsRoot()
{
    m_rootRestart->start();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Event Viewer"),
        QStringLiteral(
            "<h3>Event Viewer for Linux</h3>"
            "<p>A Windows Event Viewer work-alike for the systemd journal, the one structured place "
            "where Linux keeps its logs today, and the classic text files in <code>/var/log</code>.</p>"
            "<p>The journal is read through <code>journalctl -o json</code>: every field of every entry, "
            "newest first, a page at a time, and live with Follow. Levels are syslog's priorities in "
            "Event Viewer's names: emerg/alert/crit are Critical, err is Error, warning is Warning, "
            "notice/info are Information, debug is Verbose.</p>"
            "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
}
