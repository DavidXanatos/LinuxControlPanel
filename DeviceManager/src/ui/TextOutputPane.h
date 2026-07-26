#pragma once

#include "core/ToolRunner.h"

#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QLineEdit;

// Runs one of several external inspection tools and shows its raw output.
//
// This is where lspci -vvv, lsusb -v, udevadm and dmidecode live. It is
// deliberately a separate, lazily-populated pane: nothing here is needed to
// build the tree, so a missing tool degrades to an explanatory message.
class TextOutputPane : public QWidget
{
    Q_OBJECT

public:
    explicit TextOutputPane(QWidget *parent = nullptr);

    // Commands unavailable on this system are annotated but still listed, so
    // the user can see what would be shown if the tool were installed.
    void setCommands(const QVector<ToolRunner::Command> &commands);

    // Runs the currently selected command. Safe to call repeatedly; the first
    // call is usually triggered when the tab is first shown.
    void runCurrent();
    bool hasRun() const { return m_hasRun; }

    QString currentOutput() const;

private slots:
    void onSelectionChanged(int index);
    void onStarted(const QString &commandLine);
    void onFinished(const QString &output, bool success, const QString &errorText);
    void findNext();

private:
    void setBusy(bool busy);

    QComboBox *m_selector;
    QLabel *m_commandLabel;
    QLabel *m_noteLabel;
    QPushButton *m_runButton;
    QPushButton *m_copyButton;
    QPushButton *m_saveButton;
    QLineEdit *m_findEdit;
    QPlainTextEdit *m_output;
    ToolRunner *m_runner;
    QVector<ToolRunner::Command> m_commands;
    bool m_hasRun = false;
};
