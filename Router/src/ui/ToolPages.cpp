#include "ui/ToolPages.h"

#include "core/Cmd.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

ToolPage::ToolPage(Tool tool, const QStringList &interfaces, QWidget *parent)
    : Ui::Page(tool == Ping ? QStringLiteral("Ping") : tool == Traceroute ? QStringLiteral("Traceroute") : QStringLiteral("DNS Lookup"), parent),
      m_tool(tool)
{
    m_bar->addWidget(new QLabel(tool == Lookup ? QStringLiteral(" Name: ") : QStringLiteral(" Address: "), this));
    m_host = new QLineEdit(this);
    m_host->setPlaceholderText(tool == Lookup ? QStringLiteral("debian.org") : QStringLiteral("1.1.1.1 or a name"));
    m_host->setMinimumWidth(220);
    m_bar->addWidget(m_host);
    if (tool != Lookup) {
        m_bar->addWidget(new QLabel(QStringLiteral(" Interface: "), this));
        m_iface = new QComboBox(this);
        m_iface->addItem(QString());
        m_iface->addItems(interfaces);
        m_bar->addWidget(m_iface);
    }
    if (tool == Ping) {
        m_bar->addWidget(new QLabel(QStringLiteral(" Count: "), this));
        m_count = new QSpinBox(this);
        m_count->setRange(0, 100000);
        m_count->setValue(10);
        m_count->setSpecialValueText(QStringLiteral("until stopped"));
        m_bar->addWidget(m_count);
    }
    m_start = new QPushButton(QStringLiteral("Start"), this);
    m_bar->addWidget(m_start);
    connect(m_start, &QPushButton::clicked, this, [this] { m_proc ? stop() : start(); });
    connect(m_host, &QLineEdit::returnPressed, this, [this] {
        if (!m_proc)
            start();
    });
    m_out = new QPlainTextEdit(this);
    m_out->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_out->setFont(mono);
    m_layout->addWidget(m_out, 1);
}

void ToolPage::start()
{
    const QString host = m_host->text().trimmed();
    if (host.isEmpty())
        return;
    QString program;
    QStringList args;
    if (m_tool == Ping) {
        program = Cmd::tool("ping");
        if (m_count->value() > 0)
            args << QStringLiteral("-c") << QString::number(m_count->value());
        if (!m_iface->currentText().isEmpty())
            args << QStringLiteral("-I") << m_iface->currentText();
        args << host;
    } else if (m_tool == Traceroute) {
        program = Cmd::tool("traceroute");
        if (program.isEmpty())
            program = Cmd::tool("tracepath");
        else
            args << QStringLiteral("-n");
        if (!m_iface->currentText().isEmpty() && program.endsWith(QLatin1String("traceroute")))
            args << QStringLiteral("-i") << m_iface->currentText();
        args << host;
    } else {
        program = Cmd::tool("getent");
        args << QStringLiteral("ahosts") << host;
    }
    if (program.isEmpty()) {
        m_out->setPlainText(QStringLiteral("Not installed (%1).").arg(m_tool == Traceroute ? QStringLiteral("traceroute") : QStringLiteral("ping")));
        return;
    }
    m_out->clear();
    m_out->appendPlainText(QStringLiteral("$ %1\n").arg(Cmd::commandLine(program.section(u'/', -1), args)));
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    m_proc->setProcessEnvironment(env);
    connect(m_proc, &QProcess::readyRead, this, [this] {
        m_out->moveCursor(QTextCursor::End);
        m_out->insertPlainText(QString::fromLocal8Bit(m_proc->readAll()));
        m_out->moveCursor(QTextCursor::End);
    });
    connect(m_proc, &QProcess::finished, this, [this](int code) {
        if (m_tool == Lookup && code != 0)
            m_out->appendPlainText(QStringLiteral("(no address for this name)"));
        m_proc->deleteLater();
        m_proc = nullptr;
        m_start->setText(QStringLiteral("Start"));
    });
    m_proc->start(program, args);
    m_start->setText(QStringLiteral("Stop"));
}

void ToolPage::stop()
{
    if (m_proc)
        m_proc->terminate();
}

// ================================================================ LogPage

LogPage::LogPage(QWidget *parent)
    : Ui::Page(QStringLiteral("Log"), parent)
{
    addTool("edit-copy", QStringLiteral("Copy All"), [this] {
        QStringList lines;
        for (const Cmd::LogEntry &e : Cmd::Log::instance()->entries())
            lines << QStringLiteral("%1 %2 %3\n%4").arg(e.when.toString(Qt::ISODate), e.ok ? QStringLiteral("ok") : QStringLiteral("FAILED"),
                                                        e.command, e.output);
        QApplication::clipboard()->setText(lines.join(u'\n'));
    });
    addTool("edit-clear", QStringLiteral("Clear"), [this] {
        Cmd::Log::instance()->clear();
        refresh();
    });
    addList({QStringLiteral("Time"), QStringLiteral("Result"), QStringLiteral("Command")});
    m_list->setColumnWidth(0, 90);
    m_list->setColumnWidth(1, 60);
    m_detail = new QPlainTextEdit(this);
    m_detail->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_detail->setFont(mono);
    m_detail->setMaximumHeight(180);
    m_layout->insertWidget(m_layout->indexOf(m_list) + 1, m_detail);
    connect(m_list, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        m_detail->setPlainText(it ? it->data(0, Qt::UserRole).toString() : QString());
    });
    connect(Cmd::Log::instance(), &Cmd::Log::added, this, [this] {
        if (isVisible())
            refresh();
    });
}

void LogPage::refresh()
{
    m_list->clear();
    for (const Cmd::LogEntry &e : Cmd::Log::instance()->entries()) {
        auto *it = new QTreeWidgetItem(m_list, {e.when.toString(QStringLiteral("HH:mm:ss")), e.ok ? QStringLiteral("ok") : QStringLiteral("failed"),
                                                e.command.section(u'\n', 0, 0)});
        it->setData(0, Qt::UserRole, e.command + (e.output.isEmpty() ? QString() : QStringLiteral("\n\n") + e.output));
        if (!e.ok)
            it->setForeground(1, QColor(0xc0, 0x30, 0x30));
    }
    if (m_list->topLevelItemCount())
        m_list->scrollToItem(m_list->topLevelItem(m_list->topLevelItemCount() - 1));
    applyFilter();
    setStatus(QStringLiteral("%1 changes made from this window%2").arg(Cmd::Log::instance()->entries().size())
                  .arg(Cmd::testMode() ? QStringLiteral(" (test mode: systemctl and nmcli are not run)") : QString()));
}
