#include "ui/MainWindow.h"

#include "ui/ConnectionDialog.h"
#include "lcp/RootRestart.h"
#include "lcp/AppShell.h"
#include "lcp/InfoBanner.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

constexpr int KeyRole = Qt::UserRole; // device name or connection UUID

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

QString speedText(int mbps)
{
    if (mbps <= 0)
        return QString();
    if (mbps >= 1000 && mbps % 1000 == 0)
        return QStringLiteral("%1 Gbps").arg(mbps / 1000);
    if (mbps >= 1000)
        return QStringLiteral("%1 Gbps").arg(mbps / 1000.0, 0, 'f', 1);
    return QStringLiteral("%1 Mbps").arg(mbps);
}

QString typeText(const QString &type)
{
    static const QHash<QString, QString> names{
        {QStringLiteral("802-3-ethernet"), QStringLiteral("Ethernet")}, {QStringLiteral("ethernet"), QStringLiteral("Ethernet")},
        {QStringLiteral("802-11-wireless"), QStringLiteral("Wi-Fi")},   {QStringLiteral("wifi"), QStringLiteral("Wi-Fi")},
        {QStringLiteral("bridge"), QStringLiteral("Bridge")},           {QStringLiteral("bond"), QStringLiteral("Bond")},
        {QStringLiteral("vlan"), QStringLiteral("VLAN")},               {QStringLiteral("vpn"), QStringLiteral("VPN")},
        {QStringLiteral("wireguard"), QStringLiteral("WireGuard")},     {QStringLiteral("tun"), QStringLiteral("Tunnel")},
        {QStringLiteral("dummy"), QStringLiteral("Virtual (dummy)")},   {QStringLiteral("gsm"), QStringLiteral("Mobile broadband")},
        {QStringLiteral("bluetooth"), QStringLiteral("Bluetooth")},     {QStringLiteral("wifi-p2p"), QStringLiteral("Wi-Fi Direct")},
    };
    return names.value(type, type);
}

QString bytesText(quint64 b)
{
    static const char *const units[] = {"bytes", "KB", "MB", "GB", "TB"};
    double v = double(b);
    int u = 0;
    while (v >= 1024 && u < 4) {
        v /= 1024;
        ++u;
    }
    return u == 0 ? QStringLiteral("%1 bytes").arg(b) : QStringLiteral("%1 %2").arg(v, 0, 'f', 1).arg(QLatin1String(units[u]));
}

QString rateText(double bytesPerSecond)
{
    const double bits = bytesPerSecond * 8;
    if (bits >= 1e9)
        return QStringLiteral("%1 Gbit/s").arg(bits / 1e9, 0, 'f', 2);
    if (bits >= 1e6)
        return QStringLiteral("%1 Mbit/s").arg(bits / 1e6, 0, 'f', 1);
    if (bits >= 1e3)
        return QStringLiteral("%1 kbit/s").arg(bits / 1e3, 0, 'f', 0);
    return QStringLiteral("%1 bit/s").arg(bits, 0, 'f', 0);
}

/// "10.70.10.94/16" -> "10.70.10.94 (255.255.0.0)"
QString withMask(const QString &cidr)
{
    const int prefix = cidr.section(u'/', 1).toInt();
    if (!cidr.contains(u'.') || prefix <= 0 || prefix > 32)
        return cidr;
    const quint32 mask = prefix == 32 ? 0xffffffffu : ~(0xffffffffu >> prefix);
    return QStringLiteral("%1  (mask %2)").arg(cidr.section(u'/', 0, 0), QHostAddress(mask).toString());
}

QIcon adapterIcon(const Nm::Device &d)
{
    const bool wifi = d.type == QLatin1String("wifi");
    if (!d.isManaged())
        return Lcp::themedIcon(wifi ? "network-wireless-disconnected" : "network-wired-unavailable", QStyle::SP_DriveNetIcon);
    if (d.isConnected())
        return Lcp::themedIcon(wifi ? "network-wireless" : "network-wired-activated", QStyle::SP_DriveNetIcon);
    return Lcp::themedIcon(wifi ? "network-wireless-disconnected" : "network-wired-disconnected", QStyle::SP_DriveNetIcon);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_loader(new QFutureWatcher<Nm::Snapshot>(this)),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(QStringLiteral("Network Settings"));
    setWindowIcon(Lcp::themedIcon("preferences-system-network", QStyle::SP_DriveNetIcon));

    createActions();
    createWidgets();
    createMenus();
    createToolBar();

    connect(m_loader, &QFutureWatcher<Nm::Snapshot>::finished, this, &MainWindow::onLoaded);
    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    // States change underneath (a cable plugged in, DHCP renewing).
    auto *refreshTimer = new QTimer(this);
    refreshTimer->setInterval(5000);
    connect(refreshTimer, &QTimer::timeout, this, [this] {
        if (!m_busy && isActiveWindow())
            refresh();
    });
    refreshTimer->start();
    auto *activityTimer = new QTimer(this);
    activityTimer->setInterval(1000);
    connect(activityTimer, &QTimer::timeout, this, &MainWindow::updateActivity);
    activityTimer->start();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_adapters->header()->restoreState(settings.value(QStringLiteral("window/adapterColumns")).toByteArray());
    m_connections->header()->restoreState(settings.value(QStringLiteral("window/connectionColumns")).toByteArray());

    updateActions();
    refresh();
}

MainWindow::~MainWindow()
{
    if (m_loader->isRunning())
        m_loader->waitForFinished();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/adapterColumns"), m_adapters->header()->saveState());
    settings.setValue(QStringLiteral("window/connectionColumns"), m_connections->header()->saveState());
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_connectAction = new QAction(Lcp::themedIcon("network-connect", QStyle::SP_DialogYesButton), QStringLiteral("&Connect"), this);
    connect(m_connectAction, &QAction::triggered, this, &MainWindow::connectSelected);
    m_disconnectAction = new QAction(Lcp::themedIcon("network-disconnect", QStyle::SP_DialogNoButton), QStringLiteral("&Disconnect"), this);
    connect(m_disconnectAction, &QAction::triggered, this, &MainWindow::disconnectSelected);
    m_propertiesAction = new QAction(Lcp::themedIcon("document-properties", QStyle::SP_FileDialogDetailedView), QStringLiteral("&Properties"), this);
    m_propertiesAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    connect(m_propertiesAction, &QAction::triggered, this, &MainWindow::properties);
    m_newAction = new QAction(Lcp::themedIcon("list-add", QStyle::SP_FileDialogNewFolder), QStringLiteral("&New Connection…"), this);
    m_newAction->setShortcut(QKeySequence::New);
    connect(m_newAction, &QAction::triggered, this, &MainWindow::newConnection);
    m_deleteAction = new QAction(Lcp::themedIcon("edit-delete", QStyle::SP_TrashIcon), QStringLiteral("De&lete"), this);
    m_deleteAction->setShortcut(QKeySequence::Delete);
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteConnection);
    m_diagnoseAction = new QAction(Lcp::themedIcon("tools-wizard", QStyle::SP_MessageBoxQuestion), QStringLiteral("Dia&gnose"), this);
    connect(m_diagnoseAction, &QAction::triggered, this, &MainWindow::diagnose);
    m_refreshAction = new QAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Re&fresh"), this);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refresh);
    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, m_rootRestart, [this] { m_rootRestart->start(); });
}

void MainWindow::createWidgets()
{
    // Navigation
    m_nav = new QTreeWidget(this);
    m_nav->setHeaderHidden(true);
    m_nav->setRootIsDecorated(false);
    const auto navItem = [this](const QString &text, const QIcon &icon, Page p) {
        auto *i = new QTreeWidgetItem(m_nav, {text});
        i->setIcon(0, icon);
        i->setData(0, KeyRole, int(p));
        return i;
    };
    navItem(QStringLiteral("Network Adapters"), Lcp::themedIcon("network-wired", QStyle::SP_DriveNetIcon), AdaptersPage);
    navItem(QStringLiteral("Saved Connections"), Lcp::themedIcon("network-connect", QStyle::SP_DirLinkIcon), ConnectionsPage);
    navItem(QStringLiteral("Wi-Fi"), Lcp::themedIcon("network-wireless", QStyle::SP_DriveNetIcon), WifiPage)->setHidden(true);
    navItem(QStringLiteral("Host Name and DNS"), Lcp::themedIcon("computer", QStyle::SP_ComputerIcon), HostPage);

    // Adapters
    m_adapters = new QTreeWidget(this);
    m_adapters->setHeaderLabels({QStringLiteral("Name"), QStringLiteral("Status"), QStringLiteral("Connection"),
                                 QStringLiteral("Type"), QStringLiteral("Speed"), QStringLiteral("IPv4 Address"),
                                 QStringLiteral("MAC Address"), QStringLiteral("Device")});
    m_adapters->setRootIsDecorated(false);
    m_adapters->setAlternatingRowColors(true);
    m_adapters->setUniformRowHeights(true);
    m_adapters->setSortingEnabled(true);
    m_adapters->sortByColumn(0, Qt::AscendingOrder);
    m_adapters->setContextMenuPolicy(Qt::CustomContextMenu);
    for (int c : {0, 1, 2, 3, 4, 5, 6})
        m_adapters->header()->resizeSection(c, QList<int>{150, 190, 200, 80, 80, 150, 140}.at(c));
    m_adapterDetails = new QTextBrowser(this);
    m_activity = new QLabel(this);
    m_activity->setTextFormat(Qt::RichText);
    m_activity->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_activity->setMinimumWidth(280);
    auto *activityBox = new QGroupBox(QStringLiteral("Activity"), this);
    auto *activityLayout = new QVBoxLayout(activityBox);
    activityLayout->addWidget(m_activity);
    activityLayout->addStretch(1);
    auto *detailRow = new QWidget(this);
    auto *detailLayout = new QHBoxLayout(detailRow);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->addWidget(m_adapterDetails, 1);
    detailLayout->addWidget(activityBox);
    auto *adapterSplit = new QSplitter(Qt::Vertical, this);
    adapterSplit->addWidget(m_adapters);
    adapterSplit->addWidget(detailRow);
    adapterSplit->setStretchFactor(0, 3);
    adapterSplit->setStretchFactor(1, 2);

    // Connections
    m_connections = new QTreeWidget(this);
    m_connections->setHeaderLabels({QStringLiteral("Name"), QStringLiteral("Type"), QStringLiteral("Adapter"),
                                    QStringLiteral("Active On"), QStringLiteral("Connects Automatically"), QStringLiteral("Last Used")});
    m_connections->setRootIsDecorated(false);
    m_connections->setAlternatingRowColors(true);
    m_connections->setUniformRowHeights(true);
    m_connections->setSortingEnabled(true);
    m_connections->sortByColumn(0, Qt::AscendingOrder);
    m_connections->setContextMenuPolicy(Qt::CustomContextMenu);
    for (int c : {0, 1, 2, 3, 4})
        m_connections->header()->resizeSection(c, QList<int>{240, 100, 140, 120, 170}.at(c));
    m_connectionDetails = new QTextBrowser(this);
    auto *connSplit = new QSplitter(Qt::Vertical, this);
    connSplit->addWidget(m_connections);
    connSplit->addWidget(m_connectionDetails);
    connSplit->setStretchFactor(0, 3);
    connSplit->setStretchFactor(1, 2);

    // Wi-Fi
    auto *wifiPage = new QWidget(this);
    auto *wifiLayout = new QVBoxLayout(wifiPage);
    wifiLayout->setContentsMargins(0, 0, 0, 0);
    m_wifiHint = new QLabel(wifiPage);
    m_wifi = new QTreeWidget(wifiPage);
    m_wifi->setHeaderLabels({QStringLiteral("Network"), QStringLiteral("Signal"), QStringLiteral("Security"),
                             QStringLiteral("Channel"), QStringLiteral("BSSID")});
    m_wifi->setRootIsDecorated(false);
    m_wifi->setAlternatingRowColors(true);
    m_wifi->header()->resizeSection(0, 260);
    auto *wifiButtons = new QHBoxLayout;
    auto *scan = new QPushButton(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Scan"), wifiPage);
    auto *join = new QPushButton(Lcp::themedIcon("network-connect", QStyle::SP_DialogYesButton), QStringLiteral("Connect…"), wifiPage);
    connect(scan, &QPushButton::clicked, this, &MainWindow::scanWifi);
    connect(join, &QPushButton::clicked, this, &MainWindow::connectWifi);
    connect(m_wifi, &QTreeWidget::itemDoubleClicked, this, &MainWindow::connectWifi);
    wifiButtons->addWidget(m_wifiHint, 1);
    wifiButtons->addWidget(scan);
    wifiButtons->addWidget(join);
    wifiLayout->addLayout(wifiButtons);
    wifiLayout->addWidget(m_wifi, 1);

    // Host and DNS
    auto *hostPage = new QWidget(this);
    auto *hostLayout = new QVBoxLayout(hostPage);
    auto *hostBox = new QGroupBox(QStringLiteral("This computer"), hostPage);
    auto *hostForm = new QFormLayout(hostBox);
    m_hostname = new QLineEdit(hostBox);
    m_hostnameButton = new QPushButton(QStringLiteral("Change…"), hostBox);
    m_hostnameButton->setToolTip(QStringLiteral("hostnamectl set-hostname; asks for the administrator password"));
    connect(m_hostnameButton, &QPushButton::clicked, this, &MainWindow::changeHostname);
    connect(m_hostname, &QLineEdit::returnPressed, this, &MainWindow::changeHostname);
    auto *hostRow = new QHBoxLayout;
    hostRow->addWidget(m_hostname, 1);
    hostRow->addWidget(m_hostnameButton);
    hostForm->addRow(QStringLiteral("Computer name:"), hostRow);
    m_networking = new QCheckBox(QStringLiteral("Networking enabled (all adapters)"), hostBox);
    connect(m_networking, &QCheckBox::clicked, this, [this](bool on) {
        if (!on && !confirmCutOff(nullptr, QStringLiteral("Turning networking off disconnects every adapter")))  {
            m_networking->setChecked(true);
            return;
        }
        runOp(on ? QStringLiteral("Turning networking on") : QStringLiteral("Turning networking off"),
              [on] { return Nm::setNetworking(on); });
    });
    hostForm->addRow(QString(), m_networking);
    m_dnsInUse = new QLabel(hostBox);
    m_dnsInUse->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hostForm->addRow(QStringLiteral("DNS servers in use:"), m_dnsInUse);
    hostLayout->addWidget(hostBox);
    auto *diagBox = new QGroupBox(QStringLiteral("Troubleshooter"), hostPage);
    auto *diagLayout = new QVBoxLayout(diagBox);
    m_diagnosisTitle = new QLabel(QStringLiteral("Select an adapter and click Diagnose: link, address, gateway, DNS and internet are checked in turn."), diagBox);
    m_diagnosisTitle->setWordWrap(true);
    m_diagnosis = new QTreeWidget(diagBox);
    m_diagnosis->setHeaderLabels({QStringLiteral("Check"), QStringLiteral("Result")});
    m_diagnosis->setRootIsDecorated(false);
    m_diagnosis->header()->resizeSection(0, 220);
    auto *diagButton = new QPushButton(m_diagnoseAction->icon(), QStringLiteral("Diagnose"), diagBox);
    connect(diagButton, &QPushButton::clicked, this, &MainWindow::diagnose);
    auto *diagTop = new QHBoxLayout;
    diagTop->addWidget(m_diagnosisTitle, 1);
    diagTop->addWidget(diagButton, 0, Qt::AlignTop);
    diagLayout->addLayout(diagTop);
    diagLayout->addWidget(m_diagnosis, 1);
    hostLayout->addWidget(diagBox, 1);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(adapterSplit);
    m_stack->addWidget(connSplit);
    m_stack->addWidget(wifiPage);
    m_stack->addWidget(hostPage);

    m_banner = new Lcp::InfoBanner(this, Lcp::InfoBanner::Kind::Info);
    m_banner->setText(QStringLiteral("NetworkManager does not let this user change the system's connections. "
                                                 "Viewing works; for changes restart as root."));
    m_banner->setRootRestart(m_rootRestart);
    m_banner->hide();

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    rightLayout->addWidget(m_banner);
    rightLayout->addWidget(m_stack, 1);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_nav);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 1100});
    setCentralWidget(split);

    connect(m_nav, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (item)
            m_stack->setCurrentIndex(item->data(0, KeyRole).toInt());
        updateActions();
        updateDetails();
    });
    m_nav->setCurrentItem(m_nav->topLevelItem(0));
    for (QTreeWidget *list : {m_adapters, m_connections}) {
        connect(list, &QTreeWidget::currentItemChanged, this, [this] {
            updateActions();
            updateDetails();
        });
        connect(list, &QTreeWidget::itemDoubleClicked, this, &MainWindow::properties);
        connect(list, &QTreeWidget::customContextMenuRequested, this, [this, list](const QPoint &pos) {
            if (QTreeWidgetItem *i = list->itemAt(pos))
                list->setCurrentItem(i);
            QMenu menu(this);
            menu.addAction(m_connectAction);
            menu.addAction(m_disconnectAction);
            menu.addSeparator();
            if (list == m_adapters)
                menu.addAction(m_diagnoseAction);
            menu.addAction(m_newAction);
            if (list == m_connections)
                menu.addAction(m_deleteAction);
            menu.addSeparator();
            menu.addAction(m_propertiesAction);
            menu.exec(list->viewport()->mapToGlobal(pos));
        });
    }

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    resize(1300, 760);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *action = menuBar()->addMenu(QStringLiteral("&Action"));
    action->addAction(m_connectAction);
    action->addAction(m_disconnectAction);
    action->addSeparator();
    action->addAction(m_newAction);
    action->addAction(m_deleteAction);
    action->addSeparator();
    action->addAction(m_diagnoseAction);
    action->addAction(m_propertiesAction);
    action->addAction(m_refreshAction);

    Lcp::addHelpMenu(this, QStringLiteral("Network Settings"), [this] { showAbout(); });
}

void MainWindow::createToolBar()
{
    QToolBar *bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(m_connectAction);
    bar->addAction(m_disconnectAction);
    bar->addSeparator();
    bar->addAction(m_propertiesAction);
    bar->addAction(m_newAction);
    bar->addAction(m_deleteAction);
    bar->addSeparator();
    bar->addAction(m_diagnoseAction);
    bar->addAction(m_refreshAction);
}

// ---------------------------------------------------------------- loading

void MainWindow::refresh()
{
    if (!m_loader->isRunning())
        m_loader->setFuture(QtConcurrent::run([] { return Nm::read(); }));
}

void MainWindow::onLoaded()
{
    m_snapshot = m_loader->result();
    if (!m_snapshot.error.isEmpty())
        statusBar()->showMessage(m_snapshot.error, 10000);
    fillAdapters();
    fillConnections();

    bool wifi = false;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices))
        wifi |= d.type == QLatin1String("wifi");
    m_nav->topLevelItem(WifiPage)->setHidden(!wifi);
    if (!m_hostname->hasFocus())
        m_hostname->setText(m_snapshot.hostname);
    m_networking->setChecked(m_snapshot.networkingEnabled);
    m_dnsInUse->setText(m_snapshot.dnsInUse.isEmpty() ? QStringLiteral("none") : m_snapshot.dnsInUse.join(QStringLiteral(", ")));

    if (m_firstLoad) {
        m_firstLoad = false;
        // Whether this user may change the system's profiles at all.
        auto *watcher = new QFutureWatcher<QMap<QString, QString>>(this);
        connect(watcher, &QFutureWatcher<QMap<QString, QString>>::finished, this, [this, watcher] {
            const QString modify = watcher->result().value(QStringLiteral("settings.modify.system"));
            m_banner->setVisible(modify == QLatin1String("no"));
            watcher->deleteLater();
        });
        watcher->setFuture(QtConcurrent::run([] { return Nm::permissions(); }));
        // Start on the adapter that is connected.
        for (int i = 0; i < m_adapters->topLevelItemCount(); ++i) {
            const QString name = m_adapters->topLevelItem(i)->data(0, KeyRole).toString();
            for (const Nm::Device &d : std::as_const(m_snapshot.devices))
                if (d.name == name && d.defaultRoute)
                    m_adapters->setCurrentItem(m_adapters->topLevelItem(i));
        }
        if (!m_adapters->currentItem() && m_adapters->topLevelItemCount())
            m_adapters->setCurrentItem(m_adapters->topLevelItem(0));
        if (wifi)
            scanWifi();
    }
    updateActions();
    updateDetails();
    updateStatus();
}

void MainWindow::fillAdapters()
{
    const QString current = m_adapters->currentItem() ? m_adapters->currentItem()->data(0, KeyRole).toString() : QString();
    const QSignalBlocker block(m_adapters);
    m_adapters->setSortingEnabled(false);
    m_adapters->clear();
    for (const Nm::Device &d : std::as_const(m_snapshot.devices)) {
        QString device = d.product;
        if (!d.vendor.isEmpty() && !device.startsWith(d.vendor.section(u' ', 0, 0)))
            device = d.vendor.section(u' ', 0, 0) + u' ' + device;
        auto *i = new QTreeWidgetItem(m_adapters, {d.name, d.statusText(), d.connection, typeText(d.type), speedText(d.speedMbps),
                                                   d.ip4.isEmpty() ? QString() : d.ip4.first().section(u'/', 0, 0), d.mac,
                                                   device.trimmed()});
        i->setData(0, KeyRole, d.name);
        i->setIcon(0, adapterIcon(d));
        if (!d.isConnected()) {
            for (int c = 0; c < m_adapters->columnCount(); ++c)
                i->setForeground(c, m_adapters->palette().brush(QPalette::Disabled, QPalette::Text));
        }
        if (d.defaultRoute)
            i->setToolTip(1, QStringLiteral("The default route goes out here: this is the internet connection"));
        if (d.name == current)
            m_adapters->setCurrentItem(i);
    }
    m_adapters->setSortingEnabled(true);
}

void MainWindow::fillConnections()
{
    const QString current = m_connections->currentItem() ? m_connections->currentItem()->data(0, KeyRole).toString() : QString();
    const QSignalBlocker block(m_connections);
    m_connections->setSortingEnabled(false);
    m_connections->clear();
    for (const Nm::Connection &c : std::as_const(m_snapshot.connections)) {
        auto *i = new QTreeWidgetItem(m_connections, {c.name, typeText(c.type), c.boundTo.isEmpty() ? QStringLiteral("any") : c.boundTo,
                                                      c.active ? c.device : QString(), c.autoconnect ? QStringLiteral("Yes") : QStringLiteral("No"),
                                                      c.lastUsed.isValid() ? c.lastUsed.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("never")});
        i->setData(0, KeyRole, c.uuid);
        i->setIcon(0, c.active ? Lcp::themedIcon("network-connect", QStyle::SP_DialogYesButton) : Lcp::themedIcon("network-disconnect", QStyle::SP_DialogNoButton));
        if (c.active) {
            QFont f = i->font(0);
            f.setBold(true);
            i->setFont(0, f);
        }
        if (c.uuid == current)
            m_connections->setCurrentItem(i);
    }
    if (!m_connections->currentItem() && m_connections->topLevelItemCount())
        m_connections->setCurrentItem(m_connections->topLevelItem(0));
    m_connections->setSortingEnabled(true);
}

MainWindow::Page MainWindow::page() const
{
    return Page(m_stack->currentIndex());
}

const Nm::Device *MainWindow::currentDevice() const
{
    QString name;
    if (page() == ConnectionsPage) {
        const Nm::Connection *c = currentConnection();
        return c ? deviceOf(*c) : nullptr;
    }
    if (QTreeWidgetItem *i = m_adapters->currentItem())
        name = i->data(0, KeyRole).toString();
    for (const Nm::Device &d : m_snapshot.devices)
        if (d.name == name)
            return &d;
    return nullptr;
}

const Nm::Connection *MainWindow::currentConnection() const
{
    QString uuid;
    if (page() == AdaptersPage) {
        // An adapter's connection: the active one, else the one tied to it.
        QTreeWidgetItem *i = m_adapters->currentItem();
        if (!i)
            return nullptr;
        const QString dev = i->data(0, KeyRole).toString();
        for (const Nm::Device &d : m_snapshot.devices)
            if (d.name == dev)
                uuid = d.connectionUuid;
        if (uuid.isEmpty()) {
            for (const Nm::Connection &c : m_snapshot.connections)
                if (c.boundTo == dev)
                    return &c;
            return nullptr;
        }
    } else if (QTreeWidgetItem *i = m_connections->currentItem()) {
        uuid = i->data(0, KeyRole).toString();
    }
    for (const Nm::Connection &c : m_snapshot.connections)
        if (c.uuid == uuid)
            return &c;
    return nullptr;
}

const Nm::Device *MainWindow::deviceOf(const Nm::Connection &c) const
{
    const QString name = c.active ? c.device : c.boundTo;
    for (const Nm::Device &d : m_snapshot.devices)
        if (d.name == name)
            return &d;
    return nullptr;
}

void MainWindow::updateActions()
{
    const bool idle = !m_busy;
    const Page p = page();
    const Nm::Device *d = currentDevice();
    const Nm::Connection *c = currentConnection();
    const bool lists = p == AdaptersPage || p == ConnectionsPage;
    if (p == AdaptersPage) {
        m_connectAction->setEnabled(idle && d && d->isManaged() && !d->isConnected());
        m_disconnectAction->setEnabled(idle && d && d->isConnected());
    } else {
        m_connectAction->setEnabled(idle && p == ConnectionsPage && c && !c->active);
        m_disconnectAction->setEnabled(idle && p == ConnectionsPage && c && c->active);
    }
    m_propertiesAction->setEnabled(idle && lists && c);
    m_newAction->setEnabled(idle && lists);
    m_deleteAction->setEnabled(idle && p == ConnectionsPage && c);
    m_diagnoseAction->setEnabled(idle && (p == AdaptersPage || p == HostPage) && d);
    m_hostnameButton->setEnabled(idle);
}

void MainWindow::updateDetails()
{
    if (page() == AdaptersPage) {
        const Nm::Device *d = currentDevice();
        if (!d) {
            m_adapterDetails->setHtml(QStringLiteral("<p style='color:gray'>Select an adapter.</p>"));
            return;
        }
        QString ip4, ip6;
        for (const QString &a : d->ip4)
            ip4 += (ip4.isEmpty() ? QString() : QStringLiteral(", ")) + withMask(a);
        QString lease;
        if (d->dhcp4.contains(QStringLiteral("expiry")))
            lease = QDateTime::fromSecsSinceEpoch(d->dhcp4.value(QStringLiteral("expiry")).toLongLong()).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        const QString dhcp = d->dhcp4.isEmpty() ? QString()
                                                : QStringLiteral("yes, from %1").arg(d->dhcp4.value(QStringLiteral("dhcp_server_identifier"), QStringLiteral("?")));
        m_adapterDetails->setHtml(
            QStringLiteral("<h3>%1</h3><table>%2%3%4%5%6%7%8%9</table>")
                .arg(esc(d->name),
                     row(QStringLiteral("Status"), d->statusText() + (d->defaultRoute ? QStringLiteral(" — internet connection (default route)") : QString())),
                     row(QStringLiteral("Connection"), d->connection), row(QStringLiteral("Speed"), speedText(d->speedMbps)),
                     row(QStringLiteral("IPv4 address"), ip4), row(QStringLiteral("IPv4 gateway"), d->gateway4),
                     row(QStringLiteral("IPv4 DNS"), d->dns4.join(QStringLiteral(", "))),
                     row(QStringLiteral("DHCP"), dhcp), row(QStringLiteral("Lease expires"), lease))
                .replace(QStringLiteral("</table>"), QString())
            + QStringLiteral("%1%2%3%4%5%6%7%8%9</table>")
                  .arg(row(QStringLiteral("IPv6 addresses"), d->ip6.join(QStringLiteral(", "))),
                       row(QStringLiteral("IPv6 gateway"), d->gateway6), row(QStringLiteral("IPv6 DNS"), d->dns6.join(QStringLiteral(", "))),
                       row(QStringLiteral("DNS domain"), d->domains.join(QStringLiteral(", "))),
                       row(QStringLiteral("MAC address"), d->mac), row(QStringLiteral("MTU"), d->mtu > 0 ? QString::number(d->mtu) : QString()),
                       row(QStringLiteral("Device"), (d->vendor + u' ' + d->product).trimmed()),
                       row(QStringLiteral("Driver"), (d->driver + u' ' + d->driverVersion).trimmed()),
                       row(QStringLiteral("Firmware"), d->firmware)));
        if (m_counterDevice != d->name) {
            m_counterDevice = d->name;
            m_lastCounters = Nm::counters(d->name);
            m_counterClock.start();
            updateActivity();
        }
    } else if (page() == ConnectionsPage) {
        const Nm::Connection *c = currentConnection();
        if (!c) {
            m_connectionDetails->setHtml(QStringLiteral("<p style='color:gray'>Select a connection.</p>"));
            return;
        }
        m_connectionDetails->setHtml(
            QStringLiteral("<h3>%1</h3><table>%2%3%4%5%6%7</table><p style='color:gray'>Properties (double-click) changes its "
                           "addresses, DNS and adapter.</p>")
                .arg(esc(c->name), row(QStringLiteral("Type"), typeText(c->type)),
                     row(QStringLiteral("Status"), c->active ? QStringLiteral("Active on %1").arg(c->device) : QStringLiteral("Not active")),
                     row(QStringLiteral("Adapter"), c->boundTo.isEmpty() ? QStringLiteral("any adapter of its type") : c->boundTo),
                     row(QStringLiteral("Connects automatically"), c->autoconnect ? QStringLiteral("yes") : QStringLiteral("no")),
                     row(QStringLiteral("Last used"), c->lastUsed.isValid() ? c->lastUsed.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("never")),
                     row(QStringLiteral("UUID"), c->uuid)));
    }
}

void MainWindow::updateActivity()
{
    if (m_counterDevice.isEmpty() || page() != AdaptersPage)
        return;
    const Nm::Counters now = Nm::counters(m_counterDevice);
    const double secs = qMax<qint64>(1, m_counterClock.restart()) / 1000.0;
    const double rx = now.rxBytes >= m_lastCounters.rxBytes ? (now.rxBytes - m_lastCounters.rxBytes) / secs : 0;
    const double tx = now.txBytes >= m_lastCounters.txBytes ? (now.txBytes - m_lastCounters.txBytes) / secs : 0;
    m_lastCounters = now;
    m_activity->setText(QStringLiteral("<table cellpadding=2>"
                                       "<tr><td></td><td align=right><b>Sent</b></td><td align=right><b>Received</b></td></tr>"
                                       "<tr><td>Bytes</td><td align=right>%1</td><td align=right>%2</td></tr>"
                                       "<tr><td>Packets</td><td align=right>%3</td><td align=right>%4</td></tr>"
                                       "<tr><td>Now</td><td align=right>%5</td><td align=right>%6</td></tr></table>")
                            .arg(bytesText(now.txBytes), bytesText(now.rxBytes), QLocale().toString(now.txPackets),
                                 QLocale().toString(now.rxPackets), rateText(tx), rateText(rx)));
}

void MainWindow::updateStatus()
{
    int connected = 0;
    QString internet;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices)) {
        connected += d.isConnected();
        if (d.defaultRoute)
            internet = d.name;
    }
    QString text = QStringLiteral("%1 adapters, %2 connected — %3 saved connections — computer name %4")
                       .arg(m_snapshot.devices.size())
                       .arg(connected)
                       .arg(m_snapshot.connections.size())
                       .arg(m_snapshot.hostname);
    if (!internet.isEmpty())
        text += QStringLiteral(" — internet through %1").arg(internet);
    if (!m_snapshot.networkingEnabled)
        text += QStringLiteral(" — networking is OFF");
    m_statusLabel->setText(text);
}

// ---------------------------------------------------------------- changes

void MainWindow::runOp(const QString &what, std::function<Nm::Result()> op, std::function<void(const Nm::Result &)> done)
{
    m_busy = true;
    updateActions();
    statusBar()->showMessage(what + QStringLiteral("…"));
    auto *watcher = new QFutureWatcher<Nm::Result>(this);
    connect(watcher, &QFutureWatcher<Nm::Result>::finished, this, [this, watcher, what, done] {
        const Nm::Result r = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        if (done)
            done(r);
        else if (!r.ok)
            QMessageBox::warning(this, QStringLiteral("Network Settings"), QStringLiteral("%1 failed:\n\n%2").arg(what, r.message));
        else
            statusBar()->showMessage(what + QStringLiteral(": done"), 4000);
        updateActions();
        refresh();
    });
    watcher->setFuture(QtConcurrent::run(std::move(op)));
}

bool MainWindow::confirmCutOff(const Nm::Device *device, const QString &what)
{
    bool carries = false;
    QString name;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices)) {
        if (d.defaultRoute && (!device || device->name == d.name)) {
            carries = true;
            name = d.name;
        }
    }
    if (!carries)
        return true;
    const bool remote = qEnvironmentVariableIsSet("SSH_CONNECTION");
    return QMessageBox::warning(this, QStringLiteral("Network Settings"),
                                QStringLiteral("%1.\n\n%2 is this computer's internet connection. Remote sessions over it "
                                               "(VNC, SSH, remote desktop) drop and cannot reconnect until it is back%3.\n\nContinue?")
                                    .arg(what, name, remote ? QStringLiteral(" — and this program runs over SSH") : QString()),
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
        == QMessageBox::Yes;
}

void MainWindow::connectSelected()
{
    if (page() == AdaptersPage) {
        const Nm::Device *d = currentDevice();
        if (!d)
            return;
        const QString dev = d->name;
        runOp(QStringLiteral("Connecting %1").arg(dev), [dev] { return Nm::connectDevice(dev); });
    } else if (const Nm::Connection *c = currentConnection()) {
        // Switching profiles on an adapter takes the other one down.
        const Nm::Device *d = deviceOf(*c);
        if (d && d->isConnected() && !confirmCutOff(d, QStringLiteral("\"%1\" replaces \"%2\" on %3").arg(c->name, d->connection, d->name)))
            return;
        const QString uuid = c->uuid, name = c->name;
        runOp(QStringLiteral("Connecting %1").arg(name), [uuid] { return Nm::up(uuid); });
    }
}

void MainWindow::disconnectSelected()
{
    if (page() == AdaptersPage) {
        const Nm::Device *d = currentDevice();
        if (!d || !confirmCutOff(d, QStringLiteral("Disconnecting %1").arg(d->name)))
            return;
        const QString dev = d->name;
        runOp(QStringLiteral("Disconnecting %1").arg(dev), [dev] { return Nm::disconnectDevice(dev); });
    } else if (const Nm::Connection *c = currentConnection()) {
        if (!confirmCutOff(deviceOf(*c), QStringLiteral("Disconnecting \"%1\"").arg(c->name)))
            return;
        const QString uuid = c->uuid, name = c->name;
        runOp(QStringLiteral("Disconnecting %1").arg(name), [uuid] { return Nm::down(uuid); });
    }
}

void MainWindow::properties()
{
    if (const Nm::Connection *c = currentConnection())
        editProfile(c->uuid);
    else if (page() == AdaptersPage && currentDevice())
        statusBar()->showMessage(QStringLiteral("This adapter has no connection yet: New Connection creates one."), 6000);
}

void MainWindow::editProfile(const QString &uuid)
{
    QString error;
    const QMap<QString, QString> settings = Nm::settings(uuid, &error);
    if (settings.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Properties"), QStringLiteral("The connection could not be read:\n\n%1").arg(error));
        return;
    }
    const QString type = settings.value(QStringLiteral("connection.type"));
    QStringList adapters;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices)) {
        if (typeText(d.type) == typeText(type))
            adapters << d.name;
    }
    adapters.sort();
    ConnectionDialog dialog(settings, adapters, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QList<QPair<QString, QString>> changes = dialog.changes();
    if (changes.isEmpty())
        return;

    const Nm::Connection *c = nullptr;
    for (const Nm::Connection &k : std::as_const(m_snapshot.connections))
        if (k.uuid == uuid)
            c = &k;
    const QString device = c && c->active ? c->device : QString();
    const Nm::Device *dev = nullptr;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices))
        if (d.name == device)
            dev = &d;
    if (dev && dialog.addressingChanged()
        && !confirmCutOff(dev, QStringLiteral("The new addresses apply to %1 at once").arg(device)))
        return;

    const QString name = settings.value(QStringLiteral("connection.id"));
    runOp(QStringLiteral("Saving %1").arg(name),
          [uuid, changes, device] {
              Nm::Result r = Nm::modify(uuid, changes);
              // An active profile: apply to the running link without tearing it down.
              if (r.ok && !device.isEmpty()) {
                  const Nm::Result applied = Nm::reapply(device);
                  if (!applied.ok)
                      return Nm::Result{true, applied.message}; // saved; applied later
              }
              return r;
          },
          [this, name, uuid, device](const Nm::Result &r) {
              if (!r.ok) {
                  QMessageBox::warning(this, QStringLiteral("Properties"), QStringLiteral("\"%1\" was not changed:\n\n%2").arg(name, r.message));
              } else if (!r.message.isEmpty()) {
                  // Saved, but some change cannot be applied live (an adapter binding, say).
                  if (QMessageBox::question(this, QStringLiteral("Properties"),
                                            QStringLiteral("\"%1\" is saved, but %2 keeps the old settings until it reconnects (%3).\n\nReconnect now?")
                                                .arg(name, device, r.message))
                      == QMessageBox::Yes)
                      runOp(QStringLiteral("Reconnecting %1").arg(name), [uuid] { return Nm::up(uuid); });
              } else {
                  statusBar()->showMessage(QStringLiteral("%1 saved%2").arg(name, device.isEmpty() ? QString() : QStringLiteral(" and applied")), 5000);
              }
          });
}

void MainWindow::newConnection()
{
    QStringList ethernet;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices))
        if (d.type == QLatin1String("ethernet") && d.isManaged())
            ethernet << d.name;
    ethernet.sort();
    QString adapter;
    if (page() == AdaptersPage && currentDevice() && currentDevice()->type == QLatin1String("ethernet")) {
        adapter = currentDevice()->name;
    } else {
        bool ok = false;
        const QString any = QStringLiteral("Any Ethernet adapter");
        const QString pick = QInputDialog::getItem(this, QStringLiteral("New Connection"), QStringLiteral("An Ethernet connection for:"),
                                                   QStringList{any} + ethernet, 0, false, &ok);
        if (!ok)
            return;
        adapter = pick == any ? QString() : pick;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("New Connection"), QStringLiteral("Name:"), QLineEdit::Normal,
                                               adapter.isEmpty() ? QStringLiteral("Ethernet") : QStringLiteral("Ethernet %1").arg(adapter), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    // Created without connecting it: NetworkManager would bring it up at once
    // with autoconnect and take the adapter from its current profile.
    runOp(QStringLiteral("Creating %1").arg(name),
          [name, adapter] {
              QString uuid;
              Nm::Result r = Nm::addEthernet(name, adapter, &uuid);
              if (r.ok)
                  r.message = uuid; // handed to done()
              return r;
          },
          [this, name](const Nm::Result &r) {
              if (!r.ok) {
                  QMessageBox::warning(this, QStringLiteral("New Connection"), QStringLiteral("\"%1\" was not created:\n\n%2").arg(name, r.message));
                  return;
              }
              statusBar()->showMessage(QStringLiteral("%1 created").arg(name), 5000);
              if (!r.message.isEmpty())
                  editProfile(r.message);
          });
}

void MainWindow::deleteConnection()
{
    const Nm::Connection *c = currentConnection();
    if (!c)
        return;
    if (c->active && !confirmCutOff(deviceOf(*c), QStringLiteral("Deleting \"%1\" disconnects %2").arg(c->name, c->device)))
        return;
    if (!c->active
        && QMessageBox::question(this, QStringLiteral("Delete Connection"), QStringLiteral("Delete the connection \"%1\"?").arg(c->name))
               != QMessageBox::Yes)
        return;
    const QString uuid = c->uuid, name = c->name;
    runOp(QStringLiteral("Deleting %1").arg(name), [uuid] { return Nm::remove(uuid); });
}

void MainWindow::diagnose()
{
    const Nm::Device *d = page() == HostPage ? nullptr : currentDevice();
    if (!d) {
        // From the Host page: the adapter selected on the Adapters page, else the internet one.
        if (QTreeWidgetItem *i = m_adapters->currentItem()) {
            for (const Nm::Device &k : std::as_const(m_snapshot.devices))
                if (k.name == i->data(0, KeyRole).toString())
                    d = &k;
        }
        for (const Nm::Device &k : std::as_const(m_snapshot.devices))
            if (!d && k.defaultRoute)
                d = &k;
    }
    if (!d)
        return;
    const Nm::Device copy = *d;
    m_nav->setCurrentItem(m_nav->topLevelItem(HostPage));
    m_diagnosis->clear();
    m_diagnosisTitle->setText(QStringLiteral("Checking %1…").arg(copy.name));
    m_busy = true;
    updateActions();
    auto *watcher = new QFutureWatcher<QList<Nm::Check>>(this);
    connect(watcher, &QFutureWatcher<QList<Nm::Check>>::finished, this, [this, watcher, copy] {
        const QList<Nm::Check> checks = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        bool all = true;
        for (const Nm::Check &c : checks) {
            auto *i = new QTreeWidgetItem(m_diagnosis, {c.what, c.detail});
            i->setIcon(0, c.ok ? Lcp::themedIcon("dialog-ok-apply", QStyle::SP_DialogApplyButton) : Lcp::themedIcon("dialog-error", QStyle::SP_MessageBoxCritical));
            all &= c.ok;
        }
        m_diagnosisTitle->setText(all ? QStringLiteral("<b>%1</b>: no problem found.").arg(copy.name)
                                      : QStringLiteral("<b>%1</b>: the first failed check is where to look.").arg(copy.name));
        updateActions();
    });
    watcher->setFuture(QtConcurrent::run([copy] { return Nm::diagnose(copy); }));
}

void MainWindow::scanWifi()
{
    QString dev;
    for (const Nm::Device &d : std::as_const(m_snapshot.devices))
        if (d.type == QLatin1String("wifi") && dev.isEmpty())
            dev = d.name;
    if (dev.isEmpty())
        return;
    m_wifiHint->setText(QStringLiteral("Scanning with %1…").arg(dev));
    auto *watcher = new QFutureWatcher<QList<Nm::AccessPoint>>(this);
    connect(watcher, &QFutureWatcher<QList<Nm::AccessPoint>>::finished, this, [this, watcher, dev] {
        const QList<Nm::AccessPoint> aps = watcher->result();
        watcher->deleteLater();
        m_wifi->clear();
        for (const Nm::AccessPoint &ap : aps) {
            auto *i = new QTreeWidgetItem(m_wifi, {ap.ssid, QStringLiteral("%1 %").arg(ap.signal),
                                                   ap.security.isEmpty() ? QStringLiteral("Open") : ap.security,
                                                   QString::number(ap.channel), ap.bssid});
            i->setData(0, KeyRole, ap.security);
            const char *icon = ap.signal > 75 ? "network-wireless-signal-excellent"
                               : ap.signal > 50 ? "network-wireless-signal-good"
                               : ap.signal > 25 ? "network-wireless-signal-ok"
                                                : "network-wireless-signal-weak";
            i->setIcon(0, Lcp::themedIcon(icon, QStyle::SP_DriveNetIcon));
            if (ap.inUse) {
                QFont f = i->font(0);
                f.setBold(true);
                i->setFont(0, f);
            }
        }
        m_wifiHint->setText(QStringLiteral("%1 networks seen by %2").arg(aps.size()).arg(dev));
        m_wifi->setProperty("device", dev);
    });
    watcher->setFuture(QtConcurrent::run([dev] { return Nm::scan(dev, true); }));
}

void MainWindow::connectWifi()
{
    QTreeWidgetItem *i = m_wifi->currentItem();
    const QString dev = m_wifi->property("device").toString();
    if (!i || dev.isEmpty())
        return;
    const QString ssid = i->text(0);
    const bool open = i->data(0, KeyRole).toString().isEmpty();
    bool known = false;
    for (const Nm::Connection &c : std::as_const(m_snapshot.connections))
        known |= c.name == ssid;
    QString password;
    if (!open && !known) {
        bool ok = false;
        password = QInputDialog::getText(this, QStringLiteral("Connect to %1").arg(ssid), QStringLiteral("Network security key:"),
                                         QLineEdit::Password, QString(), &ok);
        if (!ok)
            return;
    }
    runOp(QStringLiteral("Connecting to %1").arg(ssid), [dev, ssid, password] { return Nm::connectWifi(dev, ssid, password); });
}

void MainWindow::changeHostname()
{
    const QString name = m_hostname->text().trimmed();
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$"));
    if (name == m_snapshot.hostname)
        return;
    if (!valid.match(name).hasMatch()) {
        QMessageBox::warning(this, QStringLiteral("Computer name"),
                             QStringLiteral("\"%1\" is not a valid computer name: letters, digits and hyphens, at most 63, "
                                            "not starting or ending with a hyphen.").arg(name));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("Computer name"),
                              QStringLiteral("Rename this computer from \"%1\" to \"%2\"?\n\nPrograms that are running keep the old name "
                                             "until they restart; other computers see the new one after their DNS caches expire.")
                                  .arg(m_snapshot.hostname, name))
        != QMessageBox::Yes)
        return;
    runOp(QStringLiteral("Renaming the computer to %1").arg(name), [name] { return Nm::setHostname(name); });
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About Network Settings"),
        QStringLiteral("<h3>Network Settings for Linux</h3>"
                       "<p>A Windows Network Connections work-alike for NetworkManager: the adapters with their status, "
                       "addresses and live activity; the saved connections with their IPv4, IPv6, DNS and Ethernet "
                       "properties; Wi-Fi; the computer name; and a troubleshooter.</p>"
                       "<p>Changes go through nmcli, so NetworkManager's own rules decide who may make them. An active "
                       "connection's new settings are applied to the running link without reconnecting where possible.</p>"
                       "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
}
