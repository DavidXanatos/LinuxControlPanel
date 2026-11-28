#include "ui/MainWindow.h"

#include "model/ServiceModel.h"
#include "ui/PropertiesDialog.h"
#include "lcp/RootRestart.h"
#include "lcp/AppShell.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <unistd.h>

namespace {

QString verbProgress(const QString &verb)
{
    if (verb == QLatin1String("start"))   return QStringLiteral("Starting");
    if (verb == QLatin1String("stop"))    return QStringLiteral("Stopping");
    if (verb == QLatin1String("restart")) return QStringLiteral("Restarting");
    if (verb == QLatin1String("reload"))  return QStringLiteral("Reloading");
    if (verb == QLatin1String("enable"))  return QStringLiteral("Enabling");
    if (verb == QLatin1String("disable")) return QStringLiteral("Disabling");
    if (verb == QLatin1String("mask"))    return QStringLiteral("Masking");
    if (verb == QLatin1String("unmask"))  return QStringLiteral("Unmasking");
    return verb;
}

QString csvField(QString s)
{
    s.replace(u'"', QStringLiteral("\"\""));
    return u'"' + s + u'"';
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_model(new ServiceModel(this)),
      m_proxy(new ServiceFilterProxy(this)),
      m_listWatcher(new QFutureWatcher<Systemctl::Listing>(this)),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(::geteuid() == 0 ? QStringLiteral("Services (root)") : QStringLiteral("Services"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system-services"),
                                   QIcon::fromTheme(QStringLiteral("preferences-system"),
                                                    Lcp::themedIcon("system-run", QStyle::SP_ComputerIcon))));
    m_proxy->setSourceModel(m_model);

    createActions();
    createWidgets();
    createMenus();
    createToolBar();

    connect(m_listWatcher, &QFutureWatcher<Systemctl::Listing>::finished, this, &MainWindow::onListed);
    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    // Services start and stop on their own; keep the list current. In place,
    // so the selection and the scroll position stay.
    m_autoRefresh = new QTimer(this);
    m_autoRefresh->setInterval(10000);
    connect(m_autoRefresh, &QTimer::timeout, this, [this] {
        if (!m_running && isActiveWindow())
            refresh();
    });
    m_autoRefresh->start();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_splitter->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
    m_table->horizontalHeader()->restoreState(settings.value(QStringLiteral("window/columns")).toByteArray());
    if (settings.contains(QStringLiteral("window/sidePane")))
        m_sidePaneAction->setChecked(settings.value(QStringLiteral("window/sidePane")).toBool());

    updateActions();
    refresh();
}

MainWindow::~MainWindow()
{
    if (m_listWatcher->isRunning())
        m_listWatcher->waitForFinished();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/splitter"), m_splitter->saveState());
    settings.setValue(QStringLiteral("window/columns"), m_table->horizontalHeader()->saveState());
    settings.setValue(QStringLiteral("window/sidePane"), m_sidePaneAction->isChecked());
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_startAction = new QAction(ServiceModel::statusIcon(Service::Status::Running), QStringLiteral("&Start"), this);
    m_stopAction = new QAction(ServiceModel::statusIcon(Service::Status::Stopped), QStringLiteral("S&top"), this);
    m_restartAction = new QAction(ServiceModel::statusIcon(Service::Status::Starting), QStringLiteral("&Restart"), this);
    m_reloadAction = new QAction(QStringLiteral("Re&load"), this);
    m_reloadAction->setStatusTip(QStringLiteral("Ask the service to reread its configuration without stopping"));
    connect(m_startAction, &QAction::triggered, this, [this] { runVerb(QStringLiteral("start")); });
    connect(m_stopAction, &QAction::triggered, this, [this] { runVerb(QStringLiteral("stop")); });
    connect(m_restartAction, &QAction::triggered, this, [this] { runVerb(QStringLiteral("restart")); });
    connect(m_reloadAction, &QAction::triggered, this, [this] { runVerb(QStringLiteral("reload")); });

    m_propertiesAction = new QAction(Lcp::themedIcon("document-properties", QStyle::SP_FileDialogDetailedView),
                                     QStringLiteral("&Properties"), this);
    m_propertiesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    connect(m_propertiesAction, &QAction::triggered, this, &MainWindow::openProperties);

    m_refreshAction = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Re&fresh"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refresh);

    const auto startupAction = [this](Service::StartupType t, const QString &text) {
        auto *a = new QAction(text, this);
        a->setStatusTip(Service::startupTypeExplanation(t));
        connect(a, &QAction::triggered, this, [this, t] {
            if (const Service *s = currentService())
                setStartupType(*s, t);
        });
        return a;
    };
    m_automaticAction = startupAction(Service::StartupType::Automatic, QStringLiteral("&Automatic (enable)"));
    m_manualAction = startupAction(Service::StartupType::Manual, QStringLiteral("&Manual (disable)"));
    m_disabledAction = startupAction(Service::StartupType::Disabled, QStringLiteral("&Disabled (mask)"));

    m_exportAction = new QAction(Lcp::themedIcon("document-save", QStyle::SP_DialogSaveButton), QStringLiteral("&Export List…"), this);
    m_exportAction->setShortcut(QKeySequence::Save);
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportList);

    m_sidePaneAction = new QAction(QStringLiteral("&Extended Pane"), this);
    m_sidePaneAction->setCheckable(true);
    m_sidePaneAction->setChecked(true);

    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setStatusTip(
        QStringLiteral("Open Services again with root rights -- changes then need no password each -- and close this window"));
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, this, &MainWindow::restartAsRoot);
}

void MainWindow::createWidgets()
{
    m_table = new QTableView(this);
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(ServiceModel::NameColumn, Qt::AscendingOrder);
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
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->resizeSection(ServiceModel::NameColumn, 260);
    m_table->horizontalHeader()->setSectionResizeMode(ServiceModel::DescriptionColumn, QHeaderView::Stretch);
    m_table->horizontalHeader()->resizeSection(ServiceModel::StatusColumn, 130);
    m_table->horizontalHeader()->resizeSection(ServiceModel::StartupColumn, 110);
    m_table->horizontalHeader()->resizeSection(ServiceModel::StateColumn, 140);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::onCurrentChanged);
    connect(m_table, &QTableView::doubleClicked, this, &MainWindow::openProperties);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::showContextMenu);
    // The model changes in place on a refresh; the pane follows.
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this] {
        updateSidePane();
        updateActions();
    });

    // services.msc's "Extended" view: the selected service, with links to act.
    m_side = new QTextBrowser(this);
    m_side->setOpenLinks(false);
    m_side->setMinimumWidth(220);
    connect(m_side, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        const QString what = url.toString();
        if (what == QLatin1String("properties"))
            openProperties();
        else
            runVerb(what);
    });
    connect(m_sidePaneAction, &QAction::toggled, m_side, &QWidget::setVisible);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->addWidget(m_side);
    m_splitter->addWidget(m_table);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({280, 1000});
    setCentralWidget(m_splitter);

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    resize(1280, 800);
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
    action->addAction(m_startAction);
    action->addAction(m_stopAction);
    action->addAction(m_restartAction);
    action->addAction(m_reloadAction);
    action->addSeparator();
    QMenu *startup = action->addMenu(QStringLiteral("Startup &Type"));
    startup->addAction(m_automaticAction);
    startup->addAction(m_manualAction);
    startup->addAction(m_disabledAction);
    action->addSeparator();
    action->addAction(m_refreshAction);
    action->addAction(m_propertiesAction);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(m_sidePaneAction);
    QAction *find = view->addAction(QStringLiteral("&Find…"), this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    find->setShortcut(QKeySequence::Find);

    Lcp::addHelpMenu(this, QStringLiteral("Services"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_startAction);
    bar->addAction(m_stopAction);
    bar->addAction(m_restartAction);
    bar->addSeparator();
    bar->addAction(m_propertiesAction);
    bar->addAction(m_refreshAction);
    bar->addSeparator();

    m_scopeCombo = new QComboBox(this);
    m_scopeCombo->addItem(QStringLiteral("System services"), int(Systemctl::Scope::System));
    // root has no session of its own to have user services in.
    if (::geteuid() != 0)
        m_scopeCombo->addItem(QStringLiteral("My user services"), int(Systemctl::Scope::User));
    m_scopeCombo->setToolTip(QStringLiteral("The system's services, or those of your own session (systemctl --user)"));
    connect(m_scopeCombo, &QComboBox::activated, this, [this] {
        m_firstListing = true;
        m_model->setServices({});
        refresh();
    });
    bar->addWidget(m_scopeCombo);

    bar->addWidget(new QLabel(QStringLiteral("  Show: "), this));
    m_showCombo = new QComboBox(this);
    m_showCombo->addItem(QStringLiteral("All"), int(ServiceFilterProxy::Show::All));
    m_showCombo->addItem(QStringLiteral("Running"), int(ServiceFilterProxy::Show::Running));
    m_showCombo->addItem(QStringLiteral("Stopped"), int(ServiceFilterProxy::Show::Stopped));
    m_showCombo->addItem(QStringLiteral("Failed"), int(ServiceFilterProxy::Show::Failed));
    m_showCombo->addItem(QStringLiteral("Automatic"), int(ServiceFilterProxy::Show::Automatic));
    m_showCombo->addItem(QStringLiteral("Disabled"), int(ServiceFilterProxy::Show::Disabled));
    connect(m_showCombo, &QComboBox::activated, this, [this] {
        m_proxy->setShow(ServiceFilterProxy::Show(m_showCombo->currentData().toInt()));
        updateStatus();
    });
    bar->addWidget(m_showCombo);
    bar->addSeparator();

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Find service…  (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(240);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setSearchText(text);
        updateStatus();
    });
    bar->addWidget(m_search);
}

// ---------------------------------------------------------------- listing

Systemctl::Scope MainWindow::scope() const
{
    return Systemctl::Scope(m_scopeCombo->currentData().toInt());
}

void MainWindow::refresh()
{
    if (m_listWatcher->isRunning())
        return;
    const Systemctl::Scope s = scope();
    m_listWatcher->setFuture(QtConcurrent::run([s] { return Systemctl::list(s); }));
}

void MainWindow::onListed()
{
    const Systemctl::Listing listing = m_listWatcher->result();
    m_listError = listing.error;
    const QString selected = currentService() ? currentService()->name : QString();
    m_model->setServices(listing.services);
    // A reset (another set of services) loses the selection: put it back.
    if (!selected.isEmpty() && !currentService()) {
        const int row = m_model->rowOf(selected);
        if (row >= 0)
            m_table->setCurrentIndex(m_proxy->mapFromSource(m_model->index(row, 0)));
    }
    if (m_firstListing && m_proxy->rowCount() > 0 && !currentService()) {
        m_table->setCurrentIndex(m_proxy->index(0, 0));
        m_firstListing = false;
    }
    updateActions();
    updateSidePane();
    updateStatus();
    if (m_dialog) {
        if (const Service *s = m_model->find(m_dialog->unit()))
            m_dialog->reload(*s);
    }
}

const Service *MainWindow::currentService() const
{
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid())
        return nullptr;
    return m_model->find(m_proxy->data(idx, ServiceModel::ServiceNameRole).toString());
}

void MainWindow::onCurrentChanged()
{
    updateActions();
    updateSidePane();
}

void MainWindow::updateActions()
{
    const Service *s = currentService();
    const bool idle = !m_running;
    const bool running = s && s->isRunning();
    const bool masked = s && s->isMasked();
    m_startAction->setEnabled(idle && s && !running && !masked);
    m_stopAction->setEnabled(idle && running);
    m_restartAction->setEnabled(idle && s && !masked);
    m_reloadAction->setEnabled(idle && running);
    m_propertiesAction->setEnabled(s);
    const Service::StartupType t = s ? s->startupType() : Service::StartupType::Unknown;
    // Static services have no install section: enable/disable mean nothing.
    const bool installable = s && t != Service::StartupType::Static && t != Service::StartupType::Unknown;
    m_automaticAction->setEnabled(idle && installable && t != Service::StartupType::Automatic);
    m_manualAction->setEnabled(idle && installable && t != Service::StartupType::Manual);
    m_disabledAction->setEnabled(idle && s && t != Service::StartupType::Disabled);
    if (m_dialog)
        m_dialog->setBusy(m_running);
}

void MainWindow::updateSidePane()
{
    const Service *s = currentService();
    if (!s) {
        m_side->setHtml(QStringLiteral("<p style='color:gray'>Select a service to see its description.</p>"));
        return;
    }
    QString links;
    const auto link = [&links](const char *verb, const QString &text) {
        links += QStringLiteral("<a href='%1'>%2</a> the service<br>").arg(QLatin1String(verb), text);
    };
    if (!m_running) {
        if (!s->isRunning() && !s->isMasked())
            link("start", QStringLiteral("Start"));
        if (s->isRunning()) {
            link("stop", QStringLiteral("Stop"));
            link("restart", QStringLiteral("Restart"));
        }
    }
    m_side->setHtml(QStringLiteral("<h3>%1</h3><p>%2</p><p>%3</p>"
                                   "<p><b>Description:</b><br>%4</p>"
                                   "<p><b>Startup type:</b> %5<br><span style='color:gray'>%6</span></p>"
                                   "<p><a href='properties'>Properties…</a></p>")
                        .arg(s->shortName().toHtmlEscaped(),
                             QStringLiteral("<b>Status:</b> %1").arg(Service::statusName(s->status())),
                             links, s->description.toHtmlEscaped(),
                             Service::startupTypeName(s->startupType()),
                             Service::startupTypeExplanation(s->startupType()).section(u':', 1).trimmed().toHtmlEscaped()));
}

void MainWindow::updateStatus()
{
    if (!m_listError.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("systemctl: %1").arg(m_listError));
        return;
    }
    int running = 0, failed = 0;
    // Running means a process is there: a one-shot that has done its work
    // ("Active (exited)") is not counted.
    for (const Service &s : m_model->services()) {
        running += s.status() == Service::Status::Running;
        failed += s.status() == Service::Status::Failed;
    }
    QString text = QStringLiteral("%1 services, %2 running").arg(m_model->rowCount()).arg(running);
    if (failed)
        text += QStringLiteral(", %1 failed").arg(failed);
    if (m_proxy->rowCount() != m_model->rowCount())
        text += QStringLiteral(" — %1 shown").arg(m_proxy->rowCount());
    if (m_running)
        text += QStringLiteral("  ●  ") + m_runningText;
    m_statusLabel->setText(text);
}

// ---------------------------------------------------------------- changes

void MainWindow::runVerb(const QString &verb)
{
    if (const Service *s = currentService())
        enqueue({verb}, s->name);
}

void MainWindow::setStartupType(const Service &service, Service::StartupType type)
{
    // Windows' startup types as systemctl verbs. Unmasking restores what the
    // service was before it was masked, so "Manual" from Disabled disables
    // after unmasking; neither starts nor stops the service.
    QStringList verbs;
    const bool masked = service.isMasked();
    switch (type) {
    case Service::StartupType::Automatic:
        if (masked)
            verbs << QStringLiteral("unmask");
        verbs << QStringLiteral("enable");
        break;
    case Service::StartupType::Manual:
        if (masked)
            verbs << QStringLiteral("unmask");
        verbs << QStringLiteral("disable");
        break;
    case Service::StartupType::Disabled:
        verbs << QStringLiteral("mask");
        break;
    case Service::StartupType::Static:
    case Service::StartupType::Unknown:
        return;
    }
    enqueue(verbs, service.name);
}

void MainWindow::enqueue(const QStringList &verbs, const QString &unit)
{
    for (const QString &v : verbs)
        m_queue << Step{scope(), v, unit};
    if (!m_running)
        runNext();
}

void MainWindow::runNext()
{
    if (m_queue.isEmpty()) {
        m_running = false;
        updateActions();
        updateSidePane();
        refresh();
        return;
    }
    const Step step = m_queue.takeFirst();
    m_running = true;
    m_runningText = QStringLiteral("%1 %2…").arg(verbProgress(step.verb), step.unit);
    updateActions();
    updateSidePane();
    updateStatus();

    auto *job = new SystemctlJob(step.scope, step.verb, step.unit, this);
    connect(job, &SystemctlJob::finished, this, [this, job, step](bool ok, const QString &message) {
        job->deleteLater();
        if (!ok) {
            m_queue.clear(); // the rest depended on this one
            m_running = false;
            refresh();
            updateActions();
            updateSidePane();
            updateStatus();
            QString text = QStringLiteral("Could not %1 %2.\n\n%3").arg(step.verb, step.unit, message);
            if (message.contains(QLatin1String("Access denied"), Qt::CaseInsensitive)
                || message.contains(QLatin1String("authentication"), Qt::CaseInsensitive))
                text += QStringLiteral("\n\nThe password was not given, or this user may not change system "
                                       "services. File → Restart as root runs Services as root.");
            // Masking links the unit to /dev/null in /etc/systemd/system; a
            // service whose own file is there (one an administrator wrote)
            // cannot be masked -- the file is in the way.
            if (step.verb == QLatin1String("mask") && message.contains(QLatin1String("already exists")))
                text += QStringLiteral("\n\nThis service's unit file is in /etc/systemd/system itself, where "
                                       "systemd would put the mask. Set it to Manual instead, so it no longer "
                                       "starts at boot, or remove the unit file if the service is not needed.");
            QMessageBox::warning(this, QStringLiteral("Services"), text);
            return;
        }
        statusBar()->showMessage(QStringLiteral("%1 %2: done").arg(verbProgress(step.verb), step.unit), 4000);
        runNext();
    });
    job->start();
}

// ------------------------------------------------------------------ misc

void MainWindow::openProperties()
{
    const Service *s = currentService();
    if (!s)
        return;
    if (m_dialog) {
        m_dialog->close();
        m_dialog->deleteLater();
    }
    m_dialog = new PropertiesDialog(scope(), *s, this);
    m_dialog->setAttribute(Qt::WA_DeleteOnClose);
    m_dialog->setBusy(m_running);
    const QString unit = s->name;
    connect(m_dialog, &PropertiesDialog::actionRequested, this, [this, unit](const QString &verb) {
        enqueue({verb}, unit);
    });
    connect(m_dialog, &PropertiesDialog::startupTypeRequested, this, [this, unit](Service::StartupType t) {
        if (const Service *svc = m_model->find(unit))
            setStartupType(*svc, t);
    });
    m_dialog->show();
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (!idx.isValid())
        return;
    m_table->setCurrentIndex(idx);
    QMenu menu(this);
    menu.addAction(m_startAction);
    menu.addAction(m_stopAction);
    menu.addAction(m_restartAction);
    menu.addAction(m_reloadAction);
    menu.addSeparator();
    QMenu *startup = menu.addMenu(QStringLiteral("Startup &Type"));
    startup->addAction(m_automaticAction);
    startup->addAction(m_manualAction);
    startup->addAction(m_disabledAction);
    menu.addSeparator();
    menu.addAction(m_refreshAction);
    menu.addAction(m_propertiesAction);
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void MainWindow::exportList()
{
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export List"), QStringLiteral("services.csv"),
                                                      QStringLiteral("CSV, for spreadsheets (*.csv)"));
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Export List"), file.errorString());
        return;
    }
    file.write("Name,Description,Status,Startup Type,Load,Active,Sub,Unit File State,Preset\n");
    int n = 0;
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const Service *s = m_model->find(m_proxy->data(m_proxy->index(r, 0), ServiceModel::ServiceNameRole).toString());
        if (!s)
            continue;
        const QStringList row{csvField(s->name), csvField(s->description), csvField(Service::statusName(s->status())),
                              csvField(Service::startupTypeName(s->startupType())), csvField(s->load),
                              csvField(s->active), csvField(s->sub), csvField(s->fileState), csvField(s->preset)};
        file.write(row.join(u',').toUtf8() + '\n');
        ++n;
    }
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Export List"), file.errorString());
        return;
    }
    statusBar()->showMessage(QStringLiteral("%1 services exported to %2").arg(n).arg(path), 6000);
}

void MainWindow::restartAsRoot()
{
    m_rootRestart->start();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Services"),
        QStringLiteral(
            "<h3>Services for Linux</h3>"
            "<p>A Windows Services (services.msc) work-alike for systemd: every service of the system, or of "
            "your own session, with its status and startup type, to start, stop, restart, reload and set "
            "how it starts.</p>"
            "<p>Startup types in Windows' names: <b>Automatic</b> is enabled (started at boot), <b>Manual</b> "
            "disabled (started by hand or by a dependency), <b>Disabled</b> masked (cannot be started), "
            "<b>Static</b> a service without a startup setting of its own.</p>"
            "<p>Everything goes through <code>systemctl</code>; changing a system service asks for "
            "authentication through polkit.</p>"
            "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
}
