#include "ui/MainWindow.h"

#include "core/Classifier.h"
#include "core/HwIds.h"
#include "core/Report.h"
#include "core/ToolRunner.h"
#include "model/DeviceFilterProxy.h"
#include "model/DeviceTreeModel.h"
#include "ui/DeviceSummaryPane.h"
#include "ui/IconProvider.h"
#include "ui/PropertiesDialog.h"
#include "lcp/AppShell.h"
#include "lcp/RootRestart.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QProcess>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_watcher(new QFutureWatcher<DeviceScanner::Snapshot>(this)),
      m_icons(new IconProvider),
      m_model(nullptr),
      m_proxy(new DeviceFilterProxy(this)),
      m_tree(nullptr),
      m_summary(nullptr),
      m_summaryDock(nullptr),
      m_search(nullptr),
      m_statusLabel(new QLabel(this)),
      m_problemLabel(new QLabel(this)),
      m_progress(new QProgressBar(this))
{
    // Said in the title, as an elevated window is on Windows: as root the
    // detail panes show what dmidecode and friends refuse a user.
    setWindowTitle(ToolRunner::runningAsRoot() ? QStringLiteral("Device Manager (root)")
                                               : QStringLiteral("Device Manager"));
    setWindowIcon(m_icons->categoryIcon(Category::Computer));

    m_model = new DeviceTreeModel(m_icons, this);
    m_proxy->setSourceModel(m_model);

    createActions();
    createTree();
    createSummaryDock();
    createMenus();
    createToolBar();
    createStatusBar();

    connect(m_watcher, &QFutureWatcher<DeviceScanner::Snapshot>::finished, this,
            &MainWindow::onScanFinished);

    loadSettings();
    startScan();
}

MainWindow::~MainWindow()
{
    // The scan runs on a pooled thread and captures nothing but a path, but wait
    // for it so the watcher is never destroyed mid-flight.
    if (m_watcher->isRunning())
        m_watcher->waitForFinished();
    delete m_icons;
}

// ------------------------------------------------------------------- widgets

void MainWindow::createActions()
{
    m_refreshAction = new QAction(m_icons->actionIcon(QStringLiteral("view-refresh"),
                                                      QLatin1Char('R')),
                                  QStringLiteral("&Rescan for hardware changes"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    m_refreshAction->setStatusTip(QStringLiteral("Re-read /sys/devices and rebuild the tree"));
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::startScan);

    m_propertiesAction = new QAction(m_icons->actionIcon(QStringLiteral("document-properties"),
                                                         QLatin1Char('P')),
                                     QStringLiteral("P&roperties"), this);
    m_propertiesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    m_propertiesAction->setEnabled(false);
    connect(m_propertiesAction, &QAction::triggered, this, &MainWindow::openProperties);

    m_showHiddenAction = new QAction(QStringLiteral("Show &hidden devices"), this);
    m_showHiddenAction->setCheckable(true);
    m_showHiddenAction->setStatusTip(
        QStringLiteral("Include kernel plumbing: per-CPU interfaces, memory blocks, USB "
                       "endpoints, virtual devices"));
    connect(m_showHiddenAction, &QAction::toggled, this, &MainWindow::rebuildTree);

    m_problemsOnlyAction = new QAction(QStringLiteral("Show only devices &needing attention"),
                                       this);
    m_problemsOnlyAction->setCheckable(true);
    m_problemsOnlyAction->setStatusTip(
        QStringLiteral("Filter the tree down to devices with no driver bound"));
    connect(m_problemsOnlyAction, &QAction::toggled, m_proxy,
            &DeviceFilterProxy::setProblemsOnly);
    connect(m_problemsOnlyAction, &QAction::toggled, this, [this](bool on) {
        if (on)
            m_tree->expandAll();
    });

    m_expandAction = new QAction(QStringLiteral("&Expand all"), this);
    m_expandAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    connect(m_expandAction, &QAction::triggered, this, &MainWindow::expandAll);

    m_collapseAction = new QAction(QStringLiteral("&Collapse all"), this);
    m_collapseAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));
    connect(m_collapseAction, &QAction::triggered, this, &MainWindow::collapseAll);

    m_exportAction = new QAction(QStringLiteral("&Export report…"), this);
    m_exportAction->setShortcut(QKeySequence::Save);
    m_exportAction->setStatusTip(
        QStringLiteral("Write every device and every property to a text or HTML file"));
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportReport);

    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setStatusTip(
        QStringLiteral("Open Device Manager again with root rights (asks for authentication) "
                       "and close this window"));
    // Already root, or no pkexec to get there with: nothing to restart into.
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, this, &MainWindow::restartAsRoot);
    // The window closes only once the root one is up; a cancelled or refused
    // authentication leaves it as it is.
    m_rootRestart = new RootRestart(this);
    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    m_copyAction = new QAction(QStringLiteral("&Copy device summary"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copySelectionText);

    m_copyPathAction = new QAction(QStringLiteral("Copy &sysfs path"), this);
    connect(m_copyPathAction, &QAction::triggered, this, &MainWindow::copySysfsPath);

    m_nextProblemAction = new QAction(QStringLiteral("Go to next device needing &attention"),
                                      this);
    m_nextProblemAction->setShortcut(QKeySequence(Qt::Key_F3));
    connect(m_nextProblemAction, &QAction::triggered, this, &MainWindow::jumpToNextProblem);

    // View-mode radio group.
    m_viewGroup = new QActionGroup(this);
    m_viewGroup->setExclusive(true);
    struct ModeEntry { TreeBuilder::ViewMode mode; QKeySequence shortcut; };
    const ModeEntry modes[] = {
        {TreeBuilder::ViewMode::ByType, QKeySequence(Qt::CTRL | Qt::Key_1)},
        {TreeBuilder::ViewMode::ByConnection, QKeySequence(Qt::CTRL | Qt::Key_2)},
        {TreeBuilder::ViewMode::ByBus, QKeySequence(Qt::CTRL | Qt::Key_3)},
        {TreeBuilder::ViewMode::ByResource, QKeySequence(Qt::CTRL | Qt::Key_4)},
    };
    for (const ModeEntry &entry : modes) {
        auto *action = new QAction(TreeBuilder::viewModeName(entry.mode), m_viewGroup);
        action->setCheckable(true);
        action->setShortcut(entry.shortcut);
        action->setData(static_cast<int>(entry.mode));
        if (entry.mode == m_viewMode)
            action->setChecked(true);
        connect(action, &QAction::triggered, this, [this, action] {
            m_viewMode = static_cast<TreeBuilder::ViewMode>(action->data().toInt());
            rebuildTree();
        });
    }
}

void MainWindow::createTree()
{
    m_tree = new QTreeView(this);
    m_tree->setModel(m_proxy);
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->setIconSize(QSize(20, 20));
    m_tree->setSortingEnabled(false);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(DeviceTreeModel::DeviceColumn,
                                           QHeaderView::Interactive);
    m_tree->header()->resizeSection(DeviceTreeModel::DeviceColumn, 460);
    m_tree->header()->resizeSection(DeviceTreeModel::StatusColumn, 90);
    m_tree->header()->resizeSection(DeviceTreeModel::DriverColumn, 160);
    m_tree->header()->setContextMenuPolicy(Qt::CustomContextMenu);

    setCentralWidget(m_tree);

    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &MainWindow::onSelectionChanged);
    connect(m_tree, &QTreeView::doubleClicked, this, &MainWindow::openProperties);
    connect(m_tree, &QTreeView::customContextMenuRequested, this,
            &MainWindow::showTreeContextMenu);
    // Let the user hide columns from the header itself, as well as via the menu.
    connect(m_tree->header(), &QHeaderView::customContextMenuRequested, this,
            [this](const QPoint &pos) {
                QMenu menu(this);
                for (QAction *action : m_columnActions) {
                    if (action)
                        menu.addAction(action);
                }
                menu.exec(m_tree->header()->mapToGlobal(pos));
            });
}

void MainWindow::createSummaryDock()
{
    m_summary = new DeviceSummaryPane(m_icons, this);
    connect(m_summary, &DeviceSummaryPane::propertiesRequested, this,
            &MainWindow::openProperties);

    m_summaryDock = new QDockWidget(QStringLiteral("Selected device"), this);
    m_summaryDock->setObjectName(QStringLiteral("summaryDock"));
    m_summaryDock->setWidget(m_summary);
    m_summaryDock->setAllowedAreas(Qt::RightDockWidgetArea | Qt::LeftDockWidgetArea
                                   | Qt::BottomDockWidgetArea);
    addDockWidget(Qt::RightDockWidgetArea, m_summaryDock);
    resizeDocks({m_summaryDock}, {360}, Qt::Horizontal);
}

void MainWindow::createMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    fileMenu->addAction(m_exportAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_restartAsRootAction);
    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    for (QAction *action : m_viewGroup->actions())
        viewMenu->addAction(action);
    viewMenu->addSeparator();
    viewMenu->addAction(m_showHiddenAction);
    viewMenu->addAction(m_problemsOnlyAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_expandAction);
    viewMenu->addAction(m_collapseAction);
    viewMenu->addSeparator();

    QMenu *columnsMenu = viewMenu->addMenu(QStringLiteral("Co&lumns"));
    const QString names[4] = {QStringLiteral("Device"), QStringLiteral("Status"),
                              QStringLiteral("Driver"), QStringLiteral("Location")};
    for (int i = 0; i < 4; ++i) {
        auto *action = new QAction(names[i], this);
        action->setCheckable(true);
        action->setChecked(true);
        action->setEnabled(i != DeviceTreeModel::DeviceColumn); // never hide the name
        connect(action, &QAction::toggled, this, &MainWindow::updateColumnVisibility);
        columnsMenu->addAction(action);
        m_columnActions[i] = action;
    }
    viewMenu->addSeparator();
    viewMenu->addAction(m_summaryDock->toggleViewAction());
    viewMenu->addAction(m_refreshAction);

    QMenu *deviceMenu = menuBar()->addMenu(QStringLiteral("&Device"));
    deviceMenu->addAction(m_propertiesAction);
    deviceMenu->addSeparator();
    deviceMenu->addAction(m_copyAction);
    deviceMenu->addAction(m_copyPathAction);
    deviceMenu->addSeparator();
    deviceMenu->addAction(m_nextProblemAction);

    Lcp::addHelpMenu(this, QStringLiteral("Device Manager"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    auto *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    bar->addAction(m_refreshAction);
    bar->addAction(m_propertiesAction);
    bar->addSeparator();

    // The grouping: one dropdown, as Windows' Device Manager offers it under
    // View. The View menu's radio items (and Ctrl+1..4) remain; the two mirror
    // each other, so either way in leaves both showing the current grouping.
    auto *label = new QLabel(QStringLiteral("  View: "), this);
    bar->addWidget(label);
    m_viewCombo = new QComboBox(this);
    m_viewCombo->setToolTip(QStringLiteral("How devices are grouped (Ctrl+1 … Ctrl+4)"));
    m_viewCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    const QList<QAction *> modeActions = m_viewGroup->actions();
    for (QAction *action : modeActions) {
        m_viewCombo->addItem(action->text().remove(u'&'), action->data());
        if (action->isChecked())
            m_viewCombo->setCurrentIndex(m_viewCombo->count() - 1);
        connect(action, &QAction::toggled, this, [this, action](bool on) {
            if (!on)
                return;
            const int i = m_viewCombo->findData(action->data());
            if (i >= 0 && i != m_viewCombo->currentIndex()) {
                const QSignalBlocker block(m_viewCombo); // no echo back into the action
                m_viewCombo->setCurrentIndex(i);
            }
        });
    }
    connect(m_viewCombo, &QComboBox::activated, this, [this, modeActions](int index) {
        const QVariant mode = m_viewCombo->itemData(index);
        for (QAction *action : modeActions) {
            if (action->data() == mode && !action->isChecked())
                action->trigger(); // checks it and rebuilds the tree
        }
    });
    bar->addWidget(m_viewCombo);

    bar->addSeparator();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(
        QStringLiteral("Search name, vendor, driver, modalias, sysfs path…  (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(280);
    bar->addWidget(m_search);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setSearchText(text);
        if (!text.trimmed().isEmpty())
            m_tree->expandAll();
        updateStatusBar();
    });

    auto *focusSearch = new QShortcut(QKeySequence::Find, this);
    connect(focusSearch, &QShortcut::activated, this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
}

void MainWindow::createStatusBar()
{
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);
    m_progress->setMaximumWidth(140);
    m_progress->setTextVisible(false);

    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_problemLabel);
    statusBar()->addPermanentWidget(m_progress);
}

// --------------------------------------------------------------------- scan

void MainWindow::startScan()
{
    if (m_watcher->isRunning()) {
        m_scanQueued = true;
        return;
    }
    setBusy(true, QStringLiteral("Scanning /sys/devices…"));

    // Both the sysfs walk and the id-table parse happen off the UI thread.
    m_watcher->setFuture(QtConcurrent::run([] {
        return DeviceScanner::scan();
    }));
}

void MainWindow::onScanFinished()
{
    m_snapshot = m_watcher->result();
    m_profile = SystemProfile::gather();
    m_profile.deviceCount = m_snapshot.devices.size();

    rebuildTree();
    setBusy(false);

    if (m_scanQueued) {
        m_scanQueued = false;
        startScan();
    }
}

TreeBuilder::Options MainWindow::currentOptions() const
{
    TreeBuilder::Options options;
    options.mode = m_viewMode;
    options.showHidden = m_showHiddenAction->isChecked();
    return options;
}

void MainWindow::rebuildTree()
{
    // Remember where the user was so a rebuild is not disorienting.
    const QString selected = currentKey();
    const QSet<QString> expanded = m_firstBuild ? QSet<QString>() : capturedExpandedKeys();

    // Only count what the current view actually shows, so the status bar figure
    // always agrees with the tree and with F3 navigation.
    const bool showHidden = m_showHiddenAction->isChecked();
    m_profile.problemCount = 0;
    for (const DevicePtr &d : m_snapshot.devices) {
        if (d->status != DeviceStatus::NoDriver)
            continue;
        if (!showHidden && Classifier::isPlumbing(*d))
            continue;
        ++m_profile.problemCount;
    }

    m_model->setRoot(TreeBuilder::build(m_snapshot, m_profile, currentOptions()));

    if (m_firstBuild) {
        // Device Manager opens with the category folders listed but collapsed,
        // which also keeps a large ACPI namespace from burying everything else.
        m_firstBuild = false;
    } else {
        restoreExpandedKeys(expanded);
    }

    if (!selected.isEmpty())
        selectKey(selected);

    updateColumnVisibility();
    updateStatusBar();
    onSelectionChanged();
}

// ---------------------------------------------------------------- selection

DevicePtr MainWindow::selectedDevice() const
{
    const QModelIndex index = m_tree->currentIndex();
    if (!index.isValid())
        return nullptr;
    return index.data(DeviceTreeModel::DeviceRole).value<DevicePtr>();
}

void MainWindow::onSelectionChanged()
{
    const QModelIndex index = m_tree->currentIndex();
    const DevicePtr device = selectedDevice();

    m_propertiesAction->setEnabled(true);
    m_copyPathAction->setEnabled(device != nullptr);

    if (device) {
        m_summary->showDevice(device);
        statusBar()->showMessage(device->sysPath, 4000);
        return;
    }

    if (!index.isValid()) {
        // Nothing selected: the root/machine summary is the useful fallback.
        m_summary->showSystem(m_profile);
        return;
    }

    if (index.data(DeviceTreeModel::IsFolderRole).toBool()) {
        const QString label = index.data(Qt::DisplayRole).toString();
        m_summary->showNothing(
            QStringLiteral("%1\n\nThis is a grouping, not a device. Expand it to see its "
                           "contents, or select a device for details.")
                .arg(label));
        return;
    }

    m_summary->showSystem(m_profile);
}

void MainWindow::openProperties()
{
    if (const DevicePtr device = selectedDevice()) {
        auto *dialog = new PropertiesDialog(device, &m_snapshot, m_icons, this);
        dialog->show();
        return;
    }

    // Folders and the empty selection both open the machine's property sheet,
    // which is where the DMI/CPU/memory information lives.
    auto *dialog = new PropertiesDialog(m_profile, &m_snapshot, m_icons, this);
    dialog->show();
}

void MainWindow::showTreeContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_tree->indexAt(pos);
    if (index.isValid())
        m_tree->setCurrentIndex(index);

    QMenu menu(this);
    menu.addAction(m_propertiesAction);
    menu.addSeparator();

    if (selectedDevice()) {
        menu.addAction(m_copyAction);
        menu.addAction(m_copyPathAction);
        menu.addSeparator();
    }
    if (index.isValid()) {
        menu.addAction(QStringLiteral("Expand this branch"), this, [this, index] {
            m_tree->expandRecursively(index);
        });
        menu.addAction(QStringLiteral("Collapse this branch"), this, [this, index] {
            m_tree->collapse(index);
        });
        menu.addSeparator();
    }
    menu.addAction(m_refreshAction);
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void MainWindow::copySelectionText()
{
    const DevicePtr device = selectedDevice();
    if (!device)
        return;

    QStringList lines;
    lines << device->displayName;
    for (const PropertyGroup &group : DeviceDetail::allGroups(*device, &m_snapshot)) {
        if (group.isEmpty())
            continue;
        lines << QStringLiteral("[%1]").arg(group.title);
        for (const PropertyItem &item : group.items)
            lines << QStringLiteral("  %1: %2").arg(item.key, item.value);
    }
    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    statusBar()->showMessage(QStringLiteral("Device details copied to the clipboard"), 3000);
}

void MainWindow::copySysfsPath()
{
    if (const DevicePtr device = selectedDevice()) {
        QApplication::clipboard()->setText(device->sysPath);
        statusBar()->showMessage(QStringLiteral("Copied %1").arg(device->sysPath), 3000);
    }
}

void MainWindow::jumpToNextProblem()
{
    // Walk the visible rows in display order, wrapping at the end.
    QVector<QModelIndex> order;
    QVector<QModelIndex> stack;
    for (int i = m_proxy->rowCount() - 1; i >= 0; --i)
        stack.append(m_proxy->index(i, 0));

    while (!stack.isEmpty()) {
        const QModelIndex index = stack.takeLast();
        order.append(index);
        for (int i = m_proxy->rowCount(index) - 1; i >= 0; --i)
            stack.append(m_proxy->index(i, 0, index));
    }

    const QModelIndex current = m_tree->currentIndex();
    int start = order.indexOf(current) + 1;
    for (int step = 0; step < order.size(); ++step) {
        const QModelIndex candidate = order.at((start + step) % order.size());
        if (!candidate.data(DeviceTreeModel::HasProblemRole).toBool())
            continue;
        m_tree->setCurrentIndex(candidate);
        m_tree->scrollTo(candidate, QAbstractItemView::PositionAtCenter);
        return;
    }
    statusBar()->showMessage(QStringLiteral("No devices are flagged as needing attention"),
                             4000);
}

// ------------------------------------------------------------------- export

void MainWindow::exportReport()
{
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export device report"),
        QStringLiteral("devices-%1.html").arg(m_profile.hostname),
        QStringLiteral("HTML report (*.html *.htm);;Plain text (*.txt)"), &selectedFilter);
    if (path.isEmpty())
        return;

    Report::Options options;
    options.includeHidden = m_showHiddenAction->isChecked();

    const bool html = selectedFilter.startsWith(QStringLiteral("HTML"))
                      || path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
                      || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive);

    setBusy(true, QStringLiteral("Generating report…"));
    const QString content = html ? Report::toHtml(m_snapshot, m_profile, options)
                                 : Report::toPlainText(m_snapshot, m_profile, options);

    QSaveFile file(path);
    const bool ok = file.open(QIODevice::WriteOnly | QIODevice::Text)
                    && file.write(content.toUtf8()) >= 0 && file.commit();
    setBusy(false);

    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Export failed"),
                             QStringLiteral("Could not write %1:\n%2")
                                 .arg(path, file.errorString()));
        return;
    }
    statusBar()->showMessage(QStringLiteral("Report written to %1").arg(path), 6000);
}

// -------------------------------------------------------------------- state

QSet<QString> MainWindow::capturedExpandedKeys() const
{
    QSet<QString> keys;
    QVector<QModelIndex> stack;
    for (int i = 0; i < m_proxy->rowCount(); ++i)
        stack.append(m_proxy->index(i, 0));

    while (!stack.isEmpty()) {
        const QModelIndex index = stack.takeLast();
        if (m_tree->isExpanded(index))
            keys.insert(index.data(DeviceTreeModel::PersistentKeyRole).toString());
        for (int i = 0; i < m_proxy->rowCount(index); ++i)
            stack.append(m_proxy->index(i, 0, index));
    }
    return keys;
}

void MainWindow::restoreExpandedKeys(const QSet<QString> &keys)
{
    if (keys.isEmpty())
        return;

    QVector<QModelIndex> stack;
    for (int i = 0; i < m_proxy->rowCount(); ++i)
        stack.append(m_proxy->index(i, 0));

    while (!stack.isEmpty()) {
        const QModelIndex index = stack.takeLast();
        if (keys.contains(index.data(DeviceTreeModel::PersistentKeyRole).toString()))
            m_tree->expand(index);
        for (int i = 0; i < m_proxy->rowCount(index); ++i)
            stack.append(m_proxy->index(i, 0, index));
    }
}

QString MainWindow::currentKey() const
{
    const QModelIndex index = m_tree->currentIndex();
    return index.isValid() ? index.data(DeviceTreeModel::PersistentKeyRole).toString()
                           : QString();
}

void MainWindow::selectKey(const QString &key)
{
    const QModelIndex source = m_model->indexForKey(key);
    if (!source.isValid())
        return;
    const QModelIndex mapped = m_proxy->mapFromSource(source);
    if (!mapped.isValid())
        return;
    m_tree->setCurrentIndex(mapped);
    m_tree->scrollTo(mapped, QAbstractItemView::PositionAtCenter);
}

void MainWindow::expandAll()
{
    m_tree->expandAll();
}

void MainWindow::collapseAll()
{
    m_tree->collapseAll();
    m_tree->expandToDepth(0);
}

void MainWindow::updateColumnVisibility()
{
    for (int i = 0; i < DeviceTreeModel::ColumnCount; ++i) {
        if (m_columnActions[i])
            m_tree->setColumnHidden(i, !m_columnActions[i]->isChecked());
    }
}

void MainWindow::setBusy(bool busy, const QString &message)
{
    m_progress->setVisible(busy);
    m_refreshAction->setEnabled(!busy);
    if (busy && !message.isEmpty())
        m_statusLabel->setText(message);
    else if (!busy)
        updateStatusBar();
}

void MainWindow::updateStatusBar()
{
    QStringList parts;
    parts << QStringLiteral("%1 devices").arg(m_snapshot.devices.size());
    if (!m_showHiddenAction->isChecked() && m_model->rootItem()) {
        const int shown = m_model->rootItem()->deviceCountBelow();
        if (shown != m_snapshot.devices.size())
            parts << QStringLiteral("%1 shown").arg(shown);
    }
    parts << QStringLiteral("scanned in %1 ms").arg(m_snapshot.elapsedMs);
    if (m_proxy->isFiltering())
        parts << QStringLiteral("filtered");
    parts << TreeBuilder::viewModeName(m_viewMode);

    m_statusLabel->setText(parts.join(QStringLiteral("  •  ")));

    if (m_profile.problemCount > 0) {
        m_problemLabel->setText(QStringLiteral("  ⚠ %1 need attention  ")
                                    .arg(m_profile.problemCount));
        m_problemLabel->setStyleSheet(QStringLiteral("color: #b06000; font-weight: 600;"));
        m_problemLabel->setToolTip(
            QStringLiteral("Devices present on a real bus with no kernel driver bound.\n"
                           "Press F3 to jump to the next one."));
    } else {
        m_problemLabel->setText(QStringLiteral("  All devices have drivers  "));
        m_problemLabel->setStyleSheet(QStringLiteral("color: #3a7a3a;"));
        m_problemLabel->setToolTip(QString());
    }
}

void MainWindow::restartAsRoot()
{
    m_rootRestart->start();
}

void MainWindow::showAbout()
{
    const QStringList sources = HwIds::instance().sourceFiles();

    QStringList tools;
    for (const QString &tool : {QStringLiteral("lspci"), QStringLiteral("lsusb"),
                                QStringLiteral("lsblk"), QStringLiteral("lscpu"),
                                QStringLiteral("udevadm"), QStringLiteral("dmidecode"),
                                QStringLiteral("i2cdetect"), QStringLiteral("ethtool"),
                                QStringLiteral("smartctl")}) {
        tools << QStringLiteral("%1 %2").arg(ToolRunner::available(tool)
                                                 ? QStringLiteral("✓")
                                                 : QStringLiteral("✗"),
                                             tool);
    }

    QMessageBox::about(
        this, QStringLiteral("About Device Manager"),
        QStringLiteral(
            "<h3>Device Manager for Linux</h3>"
            "<p>A Windows Device Manager work-alike. The hierarchy comes from "
            "<code>/sys/devices</code> — the same source <code>lspci</code>, "
            "<code>lsusb</code> and <code>lsblk</code> read — which is why the "
            "\"by connection\" view shows the real bus topology rather than a "
            "merge of unrelated command outputs.</p>"
            "<p>Human-readable names are resolved from the distribution's hardware "
            "ID tables. External tools are used only for the deep-detail panes.</p>"
            "<p><b>ID tables in use:</b><br>%1</p>"
            "<p><b>Optional tools detected:</b><br>%2</p>"
            "<p><b>Privileges:</b> running as %3. Some data (DMI serials, full PCI "
            "capability decoding, SMART, dmidecode) is only readable as root.</p>"
            "<p>Built with Qt %4.</p>")
            .arg(sources.isEmpty() ? QStringLiteral("<i>none found — names will show as "
                                                    "raw IDs</i>")
                                   : sources.join(QStringLiteral("<br>")),
                 tools.join(QStringLiteral(" &nbsp; ")),
                 ToolRunner::runningAsRoot() ? QStringLiteral("<b>root</b>")
                                             : QStringLiteral("an unprivileged user"),
                 QLatin1String(qVersion())));
}

// ----------------------------------------------------------------- settings

void MainWindow::loadSettings()
{
    // Organisation and application names are set in main(), so the default
    // constructor picks the right file. Passing them here would be a vexing parse.
    QSettings settings;

    restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("windowState")).toByteArray());
    if (!settings.contains(QStringLiteral("geometry")))
        resize(1180, 760);

    m_viewMode = static_cast<TreeBuilder::ViewMode>(
        settings.value(QStringLiteral("viewMode"), 0).toInt());
    for (QAction *action : m_viewGroup->actions()) {
        if (action->data().toInt() == static_cast<int>(m_viewMode))
            action->setChecked(true);
    }

    m_showHiddenAction->setChecked(settings.value(QStringLiteral("showHidden"), false).toBool());

    const QStringList hidden =
        settings.value(QStringLiteral("hiddenColumns")).toStringList();
    for (int i = 0; i < DeviceTreeModel::ColumnCount; ++i) {
        if (m_columnActions[i] && hidden.contains(QString::number(i)))
            m_columnActions[i]->setChecked(false);
    }

    m_tree->header()->restoreState(
        settings.value(QStringLiteral("headerState")).toByteArray());
}

void MainWindow::saveSettings()
{
    // Organisation and application names are set in main(), so the default
    // constructor picks the right file. Passing them here would be a vexing parse.
    QSettings settings;
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.setValue(QStringLiteral("windowState"), saveState());
    settings.setValue(QStringLiteral("viewMode"), static_cast<int>(m_viewMode));
    settings.setValue(QStringLiteral("showHidden"), m_showHiddenAction->isChecked());
    settings.setValue(QStringLiteral("headerState"), m_tree->header()->saveState());

    QStringList hidden;
    for (int i = 0; i < DeviceTreeModel::ColumnCount; ++i) {
        if (m_columnActions[i] && !m_columnActions[i]->isChecked())
            hidden << QString::number(i);
    }
    settings.setValue(QStringLiteral("hiddenColumns"), hidden);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    QMainWindow::closeEvent(event);
}
