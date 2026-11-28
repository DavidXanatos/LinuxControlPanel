#pragma once

#include "ui/Widgets.h"

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QPushButton;
class QSpinBox;

/// Tools > Ping, Traceroute, DNS Lookup: a command's output as it comes.
class ToolPage : public Ui::Page
{
    Q_OBJECT
public:
    enum Tool { Ping, Traceroute, Lookup };
    ToolPage(Tool tool, const QStringList &interfaces, QWidget *parent = nullptr);
    void refresh() override {}
    void onShown() override {}

private:
    void start();
    void stop();

    Tool m_tool;
    QLineEdit *m_host = nullptr;
    QComboBox *m_iface = nullptr;
    QSpinBox *m_count = nullptr;
    QPushButton *m_start = nullptr;
    QPlainTextEdit *m_out = nullptr;
    QProcess *m_proc = nullptr;
};

/// Log: every change this window made, as the command it ran.
class LogPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit LogPage(QWidget *parent = nullptr);
    void refresh() override;

private:
    QPlainTextEdit *m_detail = nullptr;
};
