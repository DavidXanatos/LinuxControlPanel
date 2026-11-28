#pragma once

#include "core/Service.h"
#include "core/Systemctl.h"

#include <QDialog>
#include <QFutureWatcher>
#include <QMap>

class QComboBox;
class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

//
// A service's Properties, as Windows has them: General (what it is, how it
// starts, its state, and the buttons to change both), Dependencies, Log (its
// latest journal lines) and Unit File (systemctl cat). The changes themselves
// run in the main window, which reloads this dialog when they are done.
//
class PropertiesDialog : public QDialog
{
    Q_OBJECT

public:
    PropertiesDialog(Systemctl::Scope scope, const Service &service, QWidget *parent = nullptr);
    ~PropertiesDialog() override;

    QString unit() const { return m_service.name; }
    /// After a change: the list's fresh state, and everything reread.
    void reload(const Service &service);
    void setBusy(bool busy);

signals:
    void actionRequested(const QString &verb);                 // start, stop, restart, reload
    void startupTypeRequested(Service::StartupType type);

private:
    struct Details
    {
        QMap<QString, QString> props;
        QString unitFile, unitFileError, log, logError;
    };

    void startLoading();
    void showDetails(const Details &d);
    void updateButtons();

    Systemctl::Scope m_scope;
    Service m_service;
    bool m_busy = false;
    QFutureWatcher<Details> *m_watcher;

    QLabel *m_name;
    QLabel *m_description;
    QLabel *m_path;
    QLabel *m_exec;
    QLabel *m_runAs;
    QLabel *m_type;
    QComboBox *m_startup;
    QPushButton *m_applyStartup;
    QLabel *m_status;
    QLabel *m_pid;
    QLabel *m_since;
    QLabel *m_memory;
    QLabel *m_cpu;
    QLabel *m_tasks;
    QPushButton *m_startButton;
    QPushButton *m_stopButton;
    QPushButton *m_restartButton;
    QPushButton *m_reloadButton;
    QTreeWidget *m_deps;
    QPlainTextEdit *m_log;
    QPlainTextEdit *m_unitFile;
};
