#pragma once

#include "core/Service.h"
#include "core/Systemctl.h"

#include <QFutureWatcher>
#include <QMainWindow>
#include <QPointer>

class PropertiesDialog;
class RootRestart;
class ServiceFilterProxy;
class ServiceModel;

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QSplitter;
class QTableView;
class QTextBrowser;
class QTimer;

//
// Services: the list of systemd services (the system's, or the user's own),
// with Windows' Status and Startup Type, a side pane for the selected one,
// and Start / Stop / Restart / Reload and the startup type to change. Changes
// run through systemctl, which asks polkit -- the desktop's password dialog --
// when a system service is changed by a user.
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
    void onListed();
    void onCurrentChanged();
    void openProperties();
    void showContextMenu(const QPoint &pos);
    void exportList();
    void restartAsRoot();
    void showAbout();

private:
    void createActions();
    void createWidgets();
    void createMenus();
    void createToolBar();

    Systemctl::Scope scope() const;
    const Service *currentService() const;
    void runVerb(const QString &verb);                      // on the current service
    void setStartupType(const Service &service, Service::StartupType type);
    void enqueue(const QStringList &verbs, const QString &unit);
    void runNext();
    void updateActions();
    void updateSidePane();
    void updateStatus();

    ServiceModel *m_model = nullptr;
    ServiceFilterProxy *m_proxy = nullptr;
    QTableView *m_table = nullptr;
    QTextBrowser *m_side = nullptr;
    QSplitter *m_splitter = nullptr;
    QComboBox *m_scopeCombo = nullptr;
    QComboBox *m_showCombo = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_statusLabel = nullptr;
    QTimer *m_autoRefresh = nullptr;

    QAction *m_startAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_restartAction = nullptr;
    QAction *m_reloadAction = nullptr;
    QAction *m_propertiesAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_automaticAction = nullptr;
    QAction *m_manualAction = nullptr;
    QAction *m_disabledAction = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_sidePaneAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;

    QFutureWatcher<Systemctl::Listing> *m_listWatcher = nullptr;
    QString m_listError;
    bool m_firstListing = true;

    // Changes waiting to run, one systemctl call each, in order.
    struct Step
    {
        Systemctl::Scope scope;
        QString verb, unit;
    };
    QList<Step> m_queue;
    bool m_running = false;
    QString m_runningText;

    QPointer<PropertiesDialog> m_dialog;
    RootRestart *m_rootRestart = nullptr;
};
