#pragma once

#include "core/Nm.h"

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QMainWindow>

#include <functional>

namespace Lcp {
class InfoBanner;
}

class RootRestart;

class QAction;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

//
// Network Settings: Windows' Network Connections (ncpa.cpl) with the
// adapter's Status and Properties, for NetworkManager. Pages: the network
// adapters (status, live activity), the saved connections (profiles), Wi-Fi
// (when there is an adapter for it), and Host and DNS with the
// troubleshooter. Everything goes through nmcli, so NetworkManager's polkit
// rules decide who may change what -- usually the desktop user, no root.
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
    void onLoaded();
    void updateActions();
    void updateDetails();
    void updateActivity();
    void connectSelected();
    void disconnectSelected();
    void properties();
    void newConnection();
    void deleteConnection();
    void diagnose();
    void scanWifi();
    void connectWifi();
    void changeHostname();
    void showAbout();

private:
    enum Page { AdaptersPage, ConnectionsPage, WifiPage, HostPage };

    void createActions();
    void createWidgets();
    void createMenus();
    void createToolBar();
    Page page() const;
    const Nm::Device *currentDevice() const;
    const Nm::Connection *currentConnection() const;
    const Nm::Device *deviceOf(const Nm::Connection &c) const;
    /// Asks first when \a device carries the default route: a remote
    /// session (VNC, SSH) over it would drop.
    bool confirmCutOff(const Nm::Device *device, const QString &what);
    void editProfile(const QString &uuid);
    void runOp(const QString &what, std::function<Nm::Result()> op,
               std::function<void(const Nm::Result &)> done = {});
    void fillAdapters();
    void fillConnections();
    void updateStatus();

    QTreeWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTreeWidget *m_adapters = nullptr;
    QTextBrowser *m_adapterDetails = nullptr;
    QLabel *m_activity = nullptr;
    QTreeWidget *m_connections = nullptr;
    QTextBrowser *m_connectionDetails = nullptr;
    QTreeWidget *m_wifi = nullptr;
    QLabel *m_wifiHint = nullptr;
    QLineEdit *m_hostname = nullptr;
    QPushButton *m_hostnameButton = nullptr;
    QCheckBox *m_networking = nullptr;
    QLabel *m_dnsInUse = nullptr;
    QTreeWidget *m_diagnosis = nullptr;
    QLabel *m_diagnosisTitle = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    QLabel *m_statusLabel = nullptr;

    QAction *m_connectAction = nullptr;
    QAction *m_disconnectAction = nullptr;
    QAction *m_propertiesAction = nullptr;
    QAction *m_newAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_diagnoseAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;

    QFutureWatcher<Nm::Snapshot> *m_loader = nullptr;
    Nm::Snapshot m_snapshot;
    bool m_busy = false;
    bool m_firstLoad = true;

    // Activity: the selected adapter's counters a second ago.
    QString m_counterDevice;
    Nm::Counters m_lastCounters;
    QElapsedTimer m_counterClock;

    RootRestart *m_rootRestart = nullptr;
};
