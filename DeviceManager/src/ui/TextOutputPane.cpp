#include "ui/TextOutputPane.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

TextOutputPane::TextOutputPane(QWidget *parent)
    : QWidget(parent),
      m_selector(new QComboBox(this)),
      m_commandLabel(new QLabel(this)),
      m_noteLabel(new QLabel(this)),
      m_runButton(new QPushButton(QStringLiteral("Run"), this)),
      m_copyButton(new QPushButton(QStringLiteral("Copy"), this)),
      m_saveButton(new QPushButton(QStringLiteral("Save as…"), this)),
      m_findEdit(new QLineEdit(this)),
      m_output(new QPlainTextEdit(this)),
      m_runner(new ToolRunner(this))
{
    m_selector->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_output->setFont(mono);
    m_output->setReadOnly(true);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_output->setPlaceholderText(
        QStringLiteral("Choose a command above and press Run.\n\n"
                       "These are the raw outputs of the standard inspection tools, scoped to "
                       "the selected device where the tool supports it."));

    m_commandLabel->setFont(mono);
    m_commandLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_commandLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));

    m_noteLabel->setWordWrap(true);
    m_noteLabel->setVisible(false);

    m_findEdit->setPlaceholderText(QStringLiteral("Find in output (Enter for next)"));
    m_findEdit->setClearButtonEnabled(true);

    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("Command:"), this));
    top->addWidget(m_selector, 1);
    top->addWidget(m_runButton);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_findEdit, 1);
    bottom->addWidget(m_copyButton);
    bottom->addWidget(m_saveButton);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(top);
    layout->addWidget(m_commandLabel);
    layout->addWidget(m_noteLabel);
    layout->addWidget(m_output, 1);
    layout->addLayout(bottom);

    connect(m_selector, &QComboBox::currentIndexChanged, this,
            &TextOutputPane::onSelectionChanged);
    connect(m_runButton, &QPushButton::clicked, this, &TextOutputPane::runCurrent);
    connect(m_findEdit, &QLineEdit::returnPressed, this, &TextOutputPane::findNext);
    connect(m_runner, &ToolRunner::started, this, &TextOutputPane::onStarted);
    connect(m_runner, &ToolRunner::finished, this, &TextOutputPane::onFinished);

    connect(m_copyButton, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_output->toPlainText());
    });
    connect(m_saveButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, QStringLiteral("Save command output"),
            QStringLiteral("device-output.txt"),
            QStringLiteral("Text files (*.txt);;All files (*)"));
        if (path.isEmpty())
            return;
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)
            || file.write(m_output->toPlainText().toUtf8()) < 0 || !file.commit()) {
            QMessageBox::warning(this, QStringLiteral("Save failed"),
                                 QStringLiteral("Could not write %1:\n%2")
                                     .arg(path, file.errorString()));
        }
    });
}

void TextOutputPane::setCommands(const QVector<ToolRunner::Command> &commands)
{
    m_commands = commands;
    m_selector->clear();

    for (const ToolRunner::Command &cmd : commands) {
        QString label = cmd.label;
        if (!ToolRunner::available(cmd.program))
            label += QStringLiteral("  — not installed");
        else if (cmd.needsRoot && !ToolRunner::runningAsRoot())
            label += QStringLiteral("  — needs root");
        m_selector->addItem(label);
    }

    m_selector->setEnabled(!commands.isEmpty());
    m_runButton->setEnabled(!commands.isEmpty());
    if (!commands.isEmpty())
        onSelectionChanged(0);
}

void TextOutputPane::onSelectionChanged(int index)
{
    if (index < 0 || index >= m_commands.size())
        return;
    const ToolRunner::Command &cmd = m_commands.at(index);
    m_commandLabel->setText(QStringLiteral("$ %1").arg(cmd.commandLine()));
    m_noteLabel->setVisible(!cmd.note.isEmpty());
    m_noteLabel->setText(cmd.note);
    m_output->clear();
    m_hasRun = false;
}

void TextOutputPane::runCurrent()
{
    const int index = m_selector->currentIndex();
    if (index < 0 || index >= m_commands.size())
        return;
    m_hasRun = true;
    setBusy(true);
    m_runner->start(m_commands.at(index));
}

void TextOutputPane::setBusy(bool busy)
{
    m_runButton->setEnabled(!busy);
    m_runButton->setText(busy ? QStringLiteral("Running…") : QStringLiteral("Run"));
}

void TextOutputPane::onStarted(const QString &commandLine)
{
    m_output->setPlainText(QStringLiteral("Running %1 …").arg(commandLine));
}

void TextOutputPane::onFinished(const QString &output, bool success, const QString &errorText)
{
    setBusy(false);

    QString text = output;
    if (!errorText.isEmpty()) {
        if (!text.isEmpty())
            text += QStringLiteral("\n\n");
        text += QStringLiteral("--- %1 ---\n%2")
                    .arg(success ? QStringLiteral("note") : QStringLiteral("error"), errorText);
    }
    m_output->setPlainText(text);
    m_output->moveCursor(QTextCursor::Start);
}

void TextOutputPane::findNext()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    if (!m_output->find(needle)) {
        // Wrap around from the top.
        m_output->moveCursor(QTextCursor::Start);
        m_output->find(needle);
    }
}

QString TextOutputPane::currentOutput() const
{
    return m_output->toPlainText();
}
