#pragma once

#include "core/Tasks.h"

#include <QFutureWatcher>
#include <QMainWindow>

namespace Lcp {
class InfoBanner;
}

class RootRestart;
class TaskFilterProxy;
class TaskModel;

class QAction;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSplitter;
class QTableView;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

//
// Task Scheduler: the library of every scheduled thing (systemd timers, the
// crontabs, the cron.{hourly,daily,...} scripts, anacron) on the left, its
// tasks in the middle with their trigger, next and last run and result, and
// the selected one's details below. Create, run, enable/disable, edit and
// delete -- each where it is possible: a package's timer or script is never
// rewritten, only switched on or off.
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
    void onNodeChanged();
    void onCurrentChanged();
    void createTask();
    void editTask();
    void runTask();
    void toggleTask();
    void deleteTask();
    void showContextMenu(const QPoint &pos);
    void showAbout();

private:
    void createActions();
    void createWidgets();
    void createMenus();
    void createToolBar();
    void rebuildLibrary();
    const Task *currentTask() const;
    /// Runs \a op off the GUI thread (systemctl may wait for polkit);
    /// \a done gets its error ("" = fine) and output.
    void runOp(const QString &what, std::function<QString(QString *)> op,
               std::function<void(const QString &, const QString &)> done = {});
    void updateActions();
    void updateDetails();
    void updateStatus();

    TaskModel *m_model = nullptr;
    TaskFilterProxy *m_proxy = nullptr;
    QTreeWidget *m_library = nullptr;
    QTableView *m_table = nullptr;
    QTabWidget *m_details = nullptr;
    QTextBrowser *m_general = nullptr;
    QTextBrowser *m_triggers = nullptr;
    QTextBrowser *m_action = nullptr;
    QPlainTextEdit *m_history = nullptr;
    QSplitter *m_splitter = nullptr;
    QSplitter *m_vsplitter = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_statusLabel = nullptr;

    QAction *m_createAction = nullptr;
    QAction *m_runAction = nullptr;
    QAction *m_toggleAction = nullptr;
    QAction *m_editAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;

    QFutureWatcher<Tasks::Listing> *m_loader = nullptr;
    Tasks::Listing m_listing;
    QString m_select;
    bool m_busy = false;
    QFutureWatcher<QString> *m_historyWatcher = nullptr;
    QString m_historyFor;
    RootRestart *m_rootRestart = nullptr;
};
