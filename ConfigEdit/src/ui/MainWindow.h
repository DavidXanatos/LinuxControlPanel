#pragma once

#include "core/ConfigFile.h"
#include "core/ConfigScan.h"

#include <QFutureWatcher>
#include <QMainWindow>

#include <atomic>
#include <functional>

namespace Lcp {
class InfoBanner;
}

class CodeEditor;
class FindBar;
class Highlighter;
class RootRestart;

class QAction;
class QActionGroup;
class QDockWidget;
class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

//
// ConfigEdit: regedit for configuration files. The tree on the left leads
// to every configuration file (and only to them) under /etc, the home
// folder's hidden places and added folders; the file opens on the right in
// an editor with highlighting, find and replace, and careful saving.
//
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    /// Opens \a path (from the command line or the address bar), even one
    /// outside the tree; \a restoreText replaces its contents as unsaved edits.
    void openPath(const QString &path, int line = 0, const QString &restoreText = QString(), bool restore = false);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void rescan();
    void onScanned();
    void onTreeCurrentChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    bool save();
    void revert();
    void newFile();
    void addRoot();
    void removeRoot();
    void findInFiles();
    void onFileChangedOnDisk(const QString &path);
    void updateCursorStatus();
    void showAbout();

private:
    void createActions();
    void createWidgets();
    void createMenus();
    void rebuildFavorites();
    void applyFilter(const QString &text);
    bool maybeSave();
    bool loadFile(const QString &path);
    void updateTitle();
    void updateBanner();
    QTreeWidgetItem *itemForPath(const QString &path) const;
    QString currentFolder() const;
    QList<ConfigScan::Root> roots() const;
    void restartAsRoot();
    /// Package defaults: a copy in /etc (or ~) to change, a systemd drop-in.
    void customizeCopy(const QString &vendorPath);
    void addDropIn(const QString &vendorPath);
    /// Creates \a path with \a text unless it exists, then opens it.
    void createAndOpen(const QString &path, const QString &text, const QString &what);
    void offerReload(const QString &path);

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_filter = nullptr;
    QLineEdit *m_address = nullptr;
    CodeEditor *m_editor = nullptr;
    Highlighter *m_highlighter = nullptr;
    FindBar *m_findBar = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    bool m_vendor = false;            // the open file is a package default
    QDockWidget *m_resultsDock = nullptr;
    QTreeWidget *m_results = nullptr;
    QLabel *m_posLabel = nullptr;
    QLabel *m_modeLabel = nullptr;
    QLabel *m_formatLabel = nullptr;
    QLabel *m_accessLabel = nullptr;
    QMenu *m_favoritesMenu = nullptr;
    QMenu *m_syntaxMenu = nullptr;
    QActionGroup *m_syntaxGroup = nullptr;

    QAction *m_saveAction = nullptr;
    QAction *m_revertAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;
    QAction *m_wrapAction = nullptr;
    QAction *m_whitespaceAction = nullptr;

    struct ScanOutput
    {
        QList<ConfigScan::Result> results;
        PackageDb::Db db;
    };
    QFutureWatcher<ScanOutput> *m_scanner = nullptr;
    PackageDb::Db m_db;
    ConfigScan::Mode m_mode = ConfigScan::Mode::Packages;
    QAction *m_changedOnlyAction = nullptr;
    std::atomic_bool m_cancelScan{false};
    QList<ConfigScan::Result> m_scan;
    QStringList m_allFiles;           // readable files, for Find in All Files

    QString m_path;                   // the open file ("" = none)
    ConfigFile::Loaded m_loaded;
    QFileSystemWatcher *m_watcher = nullptr;
    bool m_ignoreTree = false;
    RootRestart *m_rootRestart = nullptr;
};
