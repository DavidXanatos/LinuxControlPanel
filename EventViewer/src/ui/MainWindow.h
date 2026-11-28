#pragma once

#include "core/Journal.h"
#include "core/JournalQuery.h"

#include <QFutureWatcher>
#include <QMainWindow>

namespace Lcp {
class InfoBanner;
}

class DetailsPane;
class EventModel;
class JournalFollower;
class RootRestart;

class QAction;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSortFilterProxyModel;
class QSplitter;
class QStackedWidget;
class QTableView;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

//
// Event Viewer: the views on the left (System Logs, Services, Applications,
// Boots, Log Files, Custom Views), the events of the selected one in the
// middle -- newest first, more as you scroll, live with Follow -- and the
// selected event's details below.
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
    void onNodeChanged();
    void reload();
    void loadOlder();
    void onPageLoaded();
    void onFollowedEntries(const JournalEntries &entries);
    void onCurrentEventChanged();
    void setFollowing(bool on);
    void editFilter();
    void clearFilter();
    void saveAsCustomView();
    void deleteCustomView();
    void exportEvents();
    void copySelection();
    void copyDetails();
    void showTableContextMenu(const QPoint &pos);
    void restartAsRoot();
    void showAbout();

private:
    enum NodeKind { KindNone, KindView, KindLogFile, KindCustomView };

    void createActions();
    void createMenus();
    void createToolBar();
    void createWidgets();
    void buildNavigation();
    void fillDynamicNodes();
    void fillCustomViews();
    QTreeWidgetItem *addViewNode(QTreeWidgetItem *parent, const QString &name, const QString &icon,
                                 const JournalQuery &query);

    JournalQuery effectiveQuery() const;
    void showLogFile(const QString &path);
    void updateStatus();
    void updateAccessBanner();
    void showOnly(const JournalQuery &extra); // the context menu's "events from this ..."

    // --- widgets ---------------------------------------------------------
    QTreeWidget *m_nav = nullptr;
    QTreeWidgetItem *m_servicesNode = nullptr;
    QTreeWidgetItem *m_appsNode = nullptr;
    QTreeWidgetItem *m_bootsNode = nullptr;
    QTreeWidgetItem *m_filesNode = nullptr;
    QTreeWidgetItem *m_customNode = nullptr;
    QTreeWidgetItem *m_allNode = nullptr;
    QStackedWidget *m_stack = nullptr;
    QSplitter *m_mainSplitter = nullptr;
    QSplitter *m_eventSplitter = nullptr;
    QTableView *m_table = nullptr;
    EventModel *m_model = nullptr;
    DetailsPane *m_details = nullptr;
    QPlainTextEdit *m_fileView = nullptr;
    QLabel *m_fileHeader = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    QLineEdit *m_search = nullptr;
    QTimer *m_searchDelay = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_filterLabel = nullptr;

    // --- actions ---------------------------------------------------------
    QAction *m_refreshAction = nullptr;
    QAction *m_followAction = nullptr;
    QAction *m_olderAction = nullptr;
    QAction *m_filterAction = nullptr;
    QAction *m_clearFilterAction = nullptr;
    QAction *m_saveViewAction = nullptr;
    QAction *m_deleteViewAction = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_copyDetailsAction = nullptr;
    QAction *m_detailsPaneAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;

    // --- state -----------------------------------------------------------
    JournalQuery m_viewQuery; // the selected node's view
    JournalQuery m_filter;    // the user's filter (its filter fields only)
    QString m_currentFile;    // a Log Files node is shown instead of events
    QFutureWatcher<Journal::Page> *m_pageWatcher = nullptr;
    quint64 m_generation = 0; // bumped on every view change: late pages are dropped
    quint64 m_pageGeneration = 0;
    bool m_loading = false;
    bool m_moreAvailable = false;
    QString m_lastError;
    JournalFollower *m_follower = nullptr;
    RootRestart *m_rootRestart = nullptr;
    QList<Journal::Boot> m_boots;
    QStringList m_identifiers, m_units;
};
