#include "ui/MainWindow.h"

#include "core/Cmd.h"
#include "core/SafeMode.h"
#include "lcp/AppShell.h"
#include "lcp/Elevation.h"
#include "lcp/InfoBanner.h"
#include "lcp/RootRestart.h"
#include "ui/Context.h"
#include "ui/FirewallPages.h"
#include "ui/NetworkPages.h"
#include "ui/ServicePages.h"
#include "ui/ToolPages.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QMessageBox>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(Lcp::isRoot() ? QStringLiteral("Router and Firewall (root)") : QStringLiteral("Router and Firewall"));
    setWindowIcon(Lcp::themedIcon("security-high", QStyle::SP_VistaShield));
    m_ctx = new Context(this);
    m_ctx->loadAll();

    createActions();

    auto *central = new QWidget(this);
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_banner = new Lcp::InfoBanner(central, Lcp::InfoBanner::Kind::Locked);
    m_banner->setRootRestart(m_rootRestart);
    m_banner->setText(QStringLiteral("<b>Most of this needs root.</b> As this user the network can be looked at, but the firewall "
                                     "cannot be read, and nothing can be changed."));
    m_banner->setVisible(!Lcp::isRoot());
    v->addWidget(m_banner);
    m_safeBanner = new Lcp::InfoBanner(central, Lcp::InfoBanner::Kind::Warning);
    m_safeBanner->addButton(QStringLiteral("Keep Changes"), [] { SafeMode::instance()->keep(); });
    m_safeBanner->addButton(QStringLiteral("Undo Now"), [this] {
        QString error;
        if (!SafeMode::instance()->undoNow(&error))
            QMessageBox::warning(this, QStringLiteral("Safe Mode"), error);
    });
    m_safeBanner->hide();
    v->addWidget(m_safeBanner);

    auto *split = new QSplitter(Qt::Horizontal, central);
    m_nav = new QTreeWidget(split);
    m_nav->setHeaderHidden(true);
    m_nav->setRootIsDecorated(true);
    m_nav->setIndentation(14);
    m_nav->setMinimumWidth(180);
    m_stack = new QStackedWidget(split);
    split->addWidget(m_nav);
    split->addWidget(m_stack);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 1000});
    v->addWidget(split, 1);
    setCentralWidget(central);

    buildMenu();
    connect(m_nav, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) { onPage(it); });

    m_safeLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_safeLabel);
    SafeMode *safe = SafeMode::instance();
    connect(safe, &SafeMode::stateChanged, this, &MainWindow::updateSafeMode);
    connect(safe, &SafeMode::tick, this, [this] { updateSafeMode(); });
    connect(safe, &SafeMode::rolledBack, this, [this] {
        refreshAll();
        statusBar()->showMessage(QStringLiteral("Safe Mode undid the changes."), 10000);
    });

    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 10000);
    });

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    const QString page = settings.value(QStringLiteral("window/page"), QStringLiteral("Firewall")).toString();
    showPage(page);
    if (!m_nav->currentItem())
        m_nav->setCurrentItem(m_nav->topLevelItem(0));
    updateSafeMode();
    if (Cmd::testMode())
        statusBar()->showMessage(QStringLiteral("Test mode: files go below %1; systemctl and nmcli are not run.")
                                     .arg(qEnvironmentVariable("LCP_ROUTER_ROOT")));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    SafeMode *safe = SafeMode::instance();
    if (safe->isActive() && safe->hasChanges()) {
        QMessageBox box(QMessageBox::Question, QStringLiteral("Safe Mode"),
                        QStringLiteral("Safe Mode has changes that are not kept yet. Keep them, or undo them?"), QMessageBox::Cancel, this);
        QPushButton *keep = box.addButton(QStringLiteral("Keep"), QMessageBox::AcceptRole);
        QPushButton *undo = box.addButton(QStringLiteral("Undo"), QMessageBox::DestructiveRole);
        box.exec();
        if (box.clickedButton() == keep) {
            safe->stop();
        } else if (box.clickedButton() == undo) {
            QString error;
            safe->undoNow(&error);
            safe->stop();
        } else {
            event->ignore();
            return;
        }
    }
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    if (m_current)
        settings.setValue(QStringLiteral("window/page"), m_current->title());
    QMainWindow::closeEvent(event);
}

void MainWindow::createActions()
{
    m_safeAction = new QAction(Lcp::themedIcon("security-high", QStyle::SP_VistaShield), QStringLiteral("Safe Mode"), this);
    m_safeAction->setCheckable(true);
    m_safeAction->setToolTip(QStringLiteral("Changes are undone by themselves after a countdown unless kept — so a change that cuts off "
                                            "your connection to this machine takes itself back."));
    connect(m_safeAction, &QAction::toggled, this, [this](bool on) {
        SafeMode *safe = SafeMode::instance();
        if (on == safe->isActive())
            return;
        if (on) {
            QString error;
            if (!safe->start(&error)) {
                QMessageBox::warning(this, QStringLiteral("Safe Mode"), error);
                m_safeAction->setChecked(false);
            }
        } else {
            safe->stop();
        }
    });
    m_keepAction = new QAction(Lcp::themedIcon("dialog-ok-apply", QStyle::SP_DialogApplyButton), QStringLiteral("Keep"), this);
    connect(m_keepAction, &QAction::triggered, this, [] { SafeMode::instance()->keep(); });
    m_undoAction = new QAction(Lcp::themedIcon("edit-undo", QStyle::SP_ArrowBack), QStringLiteral("Undo Now"), this);
    connect(m_undoAction, &QAction::triggered, this, [this] {
        QString error;
        if (!SafeMode::instance()->undoNow(&error))
            QMessageBox::warning(this, QStringLiteral("Safe Mode"), error);
    });
    auto *refresh = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("&Refresh"), this);
    refresh->setShortcut(QKeySequence::Refresh);
    connect(refresh, &QAction::triggered, this, &MainWindow::refreshAll);
    m_restartAsRootAction = new QAction(Lcp::themedIcon("security-high", QStyle::SP_VistaShield), QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, m_rootRestart, [this] {
        m_rootRestart->start(m_current ? QStringList{QStringLiteral("--page"), m_current->title()} : QStringList());
    });

    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_safeAction);
    bar->addAction(m_keepAction);
    bar->addAction(m_undoAction);
    bar->addSeparator();
    bar->addAction(refresh);

    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    file->addAction(QStringLiteral("&Quit"), QKeySequence::Quit, this, &QWidget::close);
    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(refresh);
    QMenu *safe = menuBar()->addMenu(QStringLiteral("&Safe Mode"));
    safe->addAction(m_safeAction);
    safe->addAction(m_keepAction);
    safe->addAction(m_undoAction);
    safe->addSeparator();
    QMenu *timeout = safe->addMenu(QStringLiteral("Undo After"));
    auto *group = new QActionGroup(this);
    const int saved = QSettings().value(QStringLiteral("safemode/timeout"), 60).toInt();
    SafeMode::instance()->setTimeout(saved);
    for (int s : {30, 60, 120, 300, 600}) {
        QAction *a = timeout->addAction(s < 120 ? QStringLiteral("%1 seconds").arg(s) : QStringLiteral("%1 minutes").arg(s / 60));
        a->setCheckable(true);
        a->setChecked(s == saved);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [s] {
            SafeMode::instance()->setTimeout(s);
            QSettings().setValue(QStringLiteral("safemode/timeout"), s);
        });
    }
    Lcp::addHelpMenu(this, QStringLiteral("Router and Firewall"), [this] { showAbout(); });
}

void MainWindow::addPage(QTreeWidgetItem *parent, const QString &title, const char *icon, Ui::Page *page)
{
    auto *it = parent ? new QTreeWidgetItem(parent, {title}) : new QTreeWidgetItem(m_nav, {title});
    it->setIcon(0, Lcp::themedIcon(icon, QStyle::SP_FileIcon));
    m_pages.insert(it, page);
    m_stack->addWidget(page);
}

void MainWindow::buildMenu()
{
    const auto folder = [this](const QString &title, const char *icon) {
        auto *it = new QTreeWidgetItem(m_nav, {title});
        it->setIcon(0, Lcp::themedIcon(icon, QStyle::SP_DirIcon));
        it->setExpanded(true);
        QFont f = it->font(0);
        f.setBold(true);
        it->setFont(0, f);
        return it;
    };
    QTreeWidgetItem *fw = folder(QStringLiteral("Firewall"), "security-high");
    addPage(fw, QStringLiteral("Overview"), "security-high", new FirewallOverviewPage(m_ctx, this));
    addPage(fw, QStringLiteral("Filter Rules"), "view-filter", new RulesPage(m_ctx, Nft::Section::Filter, this));
    addPage(fw, QStringLiteral("NAT"), "network-connect", new RulesPage(m_ctx, Nft::Section::Nat, this));
    addPage(fw, QStringLiteral("Mangle"), "tools-wizard", new RulesPage(m_ctx, Nft::Section::Mangle, this));
    addPage(fw, QStringLiteral("Raw"), "document-properties", new RulesPage(m_ctx, Nft::Section::Raw, this));
    addPage(fw, QStringLiteral("Address Lists"), "view-list-details", new AddressListsPage(m_ctx, this));
    addPage(fw, QStringLiteral("Connections"), "network-wired-activated", new ConnectionsPage(m_ctx, this));
    addPage(fw, QStringLiteral("Tables"), "applications-system", new TablesPage(m_ctx, this));

    addPage(nullptr, QStringLiteral("Interfaces"), "network-wired", new InterfacesPage(m_ctx, this));
    QTreeWidgetItem *ip = folder(QStringLiteral("IP"), "preferences-system-network");
    addPage(ip, QStringLiteral("Addresses"), "network-wired", new AddressesPage(m_ctx, this));
    addPage(ip, QStringLiteral("Routes"), "go-next", new RoutesPage(m_ctx, this));
    addPage(ip, QStringLiteral("ARP / Neighbors"), "network-connect", new NeighborsPage(m_ctx, this));
    addPage(ip, QStringLiteral("DHCP Client"), "network-wired-activated", new DhcpClientPage(m_ctx, this));
    addPage(ip, QStringLiteral("DHCP Server"), "network-card", new DhcpServerPage(m_ctx, this));
    addPage(ip, QStringLiteral("DNS"), "edit-find", new DnsPage(m_ctx, this));
    addPage(ip, QStringLiteral("Settings"), "preferences-other", new IpSettingsPage(m_ctx, this));
    addPage(nullptr, QStringLiteral("Queues"), "view-list-details", new QueuesPage(m_ctx, this));
    QTreeWidgetItem *tools = folder(QStringLiteral("Tools"), "applications-system");
    addPage(tools, QStringLiteral("Ping"), "media-playback-start", new ToolPage(ToolPage::Ping, m_ctx->interfaceNames(), this));
    addPage(tools, QStringLiteral("Traceroute"), "go-next", new ToolPage(ToolPage::Traceroute, m_ctx->interfaceNames(), this));
    addPage(tools, QStringLiteral("DNS Lookup"), "edit-find", new ToolPage(ToolPage::Lookup, {}, this));
    addPage(nullptr, QStringLiteral("Log"), "text-x-log", new LogPage(this));
}

void MainWindow::showPage(const QString &title)
{
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) {
        if (it.value()->title() == title || it.key()->text(0) == title) {
            m_nav->setCurrentItem(it.key());
            return;
        }
    }
}

void MainWindow::onPage(QTreeWidgetItem *item)
{
    Ui::Page *page = m_pages.value(item);
    if (!page) {
        // A folder: its first page.
        if (item && item->childCount())
            m_nav->setCurrentItem(item->child(0));
        return;
    }
    if (m_current && m_current != page)
        m_current->onHidden();
    m_current = page;
    m_stack->setCurrentWidget(page);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    page->onShown();
    QApplication::restoreOverrideCursor();
}

void MainWindow::refreshAll()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_ctx->loadAll();
    if (m_current)
        m_current->refresh();
    QApplication::restoreOverrideCursor();
}

void MainWindow::updateSafeMode()
{
    SafeMode *safe = SafeMode::instance();
    const bool on = safe->isActive();
    {
        const QSignalBlocker block(m_safeAction);
        m_safeAction->setChecked(on);
    }
    const int left = safe->secondsLeft();
    m_keepAction->setVisible(on);
    m_undoAction->setVisible(on);
    m_keepAction->setEnabled(left >= 0);
    m_undoAction->setEnabled(on && safe->hasChanges());
    if (on && left >= 0) {
        m_safeBanner->setText(QStringLiteral("<b>Safe Mode:</b> the changes are undone in <b>%1 s</b> unless you keep them.").arg(left));
        m_safeBanner->show();
        m_safeLabel->setText(QStringLiteral("Safe Mode — undo in %1 s").arg(left));
    } else {
        m_safeBanner->hide();
        m_safeLabel->setText(on ? QStringLiteral("Safe Mode — on") : QString());
    }
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("About Router and Firewall"),
                       QStringLiteral("<h3>Router and Firewall</h3>"
                                      "<p>What MikroTik's WinBox does for a router, for Linux: the firewall (nftables, every table — "
                                      "LinuxCP's own and other programs'), NAT, address lists and connections; interfaces, VLANs, "
                                      "bridges, bonds and WireGuard; addresses, routes and policy routing; DHCP client and server, DNS; "
                                      "queues; ping and traceroute.</p>"
                                      "<p>Network settings are kept by NetworkManager, the firewall by its own boot service, DHCP and DNS "
                                      "by a dnsmasq of its own. Safe Mode undoes changes that are not kept in time.</p>")
                           + Lcp::aboutFooter());
}
