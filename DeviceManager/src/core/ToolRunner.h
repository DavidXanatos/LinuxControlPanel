#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

// Runs one external inspection tool at a time and streams its output.
//
// The tree itself is built from sysfs, so these commands are strictly for the
// deep-detail panes: lspci -vvv, lsusb -v, udevadm info, dmidecode, and friends.
// Everything is async so a slow or root-gated command never blocks the UI.
class ToolRunner : public QObject
{
    Q_OBJECT

public:
    struct Command {
        QString label;    // shown in the pane's selector
        QString program;  // "lspci"
        QStringList args; // {"-vvv", "-s", "0000:00:02.0"}
        QString note;     // shown above the output
        bool needsRoot = false;

        QString commandLine() const;
        bool isValid() const { return !program.isEmpty(); }
    };

    explicit ToolRunner(QObject *parent = nullptr);
    ~ToolRunner() override;

    // Absolute path of program, searching PATH plus the sbin directories that
    // are often missing from a desktop session's PATH.
    static QString resolve(const QString &program);
    static bool available(const QString &program);
    static bool runningAsRoot();

    bool isBusy() const;
    void start(const Command &command);
    void cancel();

signals:
    void started(const QString &commandLine);
    void finished(const QString &output, bool success, const QString &errorText);

private:
    void handleFinished(int exitCode, QProcess::ExitStatus status);

    QProcess *m_process;
    Command m_current;
};
