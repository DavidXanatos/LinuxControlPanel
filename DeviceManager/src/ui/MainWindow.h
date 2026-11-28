#pragma once

#include "core/DeviceScanner.h"
#include "core/SystemProfile.h"
#include "model/TreeBuilder.h"

#include <QFutureWatcher>
#include <QMainWindow>
#include <QSet>

#include <memory>

class RootRestart;

class DeviceFilterProxy;
class DeviceSummaryPane;
class DeviceTreeModel;
class IconProvider;

class QAction;
class QActionGroup;
class QComboBox;
class QDockWidget;
class QTemporaryDir;
class QTimer;
class QLabel;
class QLineEdit;
class QProgressBar;
class QTreeView;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void startScan();
    void onScanFinished();
    void rebuildTree();
    void onSelectionChanged();
    void openProperties();
    void showTreeContextMenu(const QPoint &pos);
    void exportReport();
    void copySelectionText();
    void copySysfsPath();
    void expandAll();
    void collapseAll();
    void showAbout();
    void jumpToNextProblem();
    void restartAsRoot();

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createStatusBar();
    void createTree();
    void createSummaryDock();

    void loadSettings();
    void saveSettings();

    void setBusy(bool busy, const QString &message = {});
    void updateStatusBar();
    void updateColumnVisibility();

    // Selection/expansion survive a rescan and a view-mode change.
    QSet<QString> capturedExpandedKeys() const;
    void restoreExpandedKeys(const QSet<QString> &keys);
    QString currentKey() const;
    void selectKey(const QString &key);

    DevicePtr selectedDevice() const;
    TreeBuilder::Options currentOptions() const;

    // --- data ------------------------------------------------------------
    DeviceScanner::Snapshot m_snapshot;
    SystemProfile m_profile;
    QFutureWatcher<DeviceScanner::Snapshot> *m_watcher;
    bool m_scanQueued = false;

    // --- widgets ---------------------------------------------------------
    IconProvider *m_icons;
    DeviceTreeModel *m_model;
    DeviceFilterProxy *m_proxy;
    QTreeView *m_tree;
    DeviceSummaryPane *m_summary;
    QDockWidget *m_summaryDock;
    QLineEdit *m_search;
    QLabel *m_statusLabel;
    QLabel *m_problemLabel;
    QProgressBar *m_progress;

    // --- actions ---------------------------------------------------------
    QAction *m_refreshAction;
    QAction *m_propertiesAction;
    QAction *m_showHiddenAction;
    QAction *m_problemsOnlyAction;
    QAction *m_expandAction;
    QAction *m_collapseAction;
    QAction *m_exportAction;
    QAction *m_copyAction;
    QAction *m_copyPathAction;
    QAction *m_nextProblemAction;
    QAction *m_restartAsRootAction = nullptr;
    QActionGroup *m_viewGroup;
    QComboBox *m_viewCombo = nullptr; // the toolbar's grouping, mirroring m_viewGroup

    // "Restart as root": pkexec, and the wait for the root window.
    RootRestart *m_rootRestart = nullptr;
    QAction *m_columnActions[4] = {nullptr, nullptr, nullptr, nullptr};

    TreeBuilder::ViewMode m_viewMode = TreeBuilder::ViewMode::ByType;
    // Keys expanded by default the first time a view is shown.
    bool m_firstBuild = true;
};
