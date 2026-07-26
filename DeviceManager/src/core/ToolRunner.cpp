#include "core/ToolRunner.h"

#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <unistd.h>

QString ToolRunner::Command::commandLine() const
{
    QStringList parts;
    parts << program;
    for (const QString &a : args)
        parts << (a.contains(QLatin1Char(' ')) ? QStringLiteral("\"%1\"").arg(a) : a);
    return parts.join(QLatin1Char(' '));
}

ToolRunner::ToolRunner(QObject *parent)
    : QObject(parent), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    // Tools localise their output; keep it stable and parseable.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    m_process->setProcessEnvironment(env);

    connect(m_process, &QProcess::finished, this, &ToolRunner::handleFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit finished({}, false,
                          QStringLiteral("Could not start \"%1\". Is it installed?")
                              .arg(m_current.program));
        }
    });
}

ToolRunner::~ToolRunner()
{
    cancel();
}

QString ToolRunner::resolve(const QString &program)
{
    if (program.contains(QLatin1Char('/')))
        return QFileInfo::exists(program) ? program : QString();

    QString found = QStandardPaths::findExecutable(program);
    if (!found.isEmpty())
        return found;

    // Desktop sessions frequently omit the sbin directories from PATH even
    // though the tools (dmidecode, lspci on some distros) live there.
    static const QStringList extra = {
        QStringLiteral("/usr/sbin"), QStringLiteral("/sbin"),
        QStringLiteral("/usr/local/sbin"), QStringLiteral("/usr/bin"),
        QStringLiteral("/bin"),
    };
    return QStandardPaths::findExecutable(program, extra);
}

bool ToolRunner::available(const QString &program)
{
    return !resolve(program).isEmpty();
}

bool ToolRunner::runningAsRoot()
{
    return ::geteuid() == 0;
}

bool ToolRunner::isBusy() const
{
    return m_process->state() != QProcess::NotRunning;
}

void ToolRunner::start(const Command &command)
{
    cancel();
    m_current = command;

    const QString path = resolve(command.program);
    if (path.isEmpty()) {
        emit finished({}, false,
                      QStringLiteral("\"%1\" is not installed.\n\n"
                                     "Install it to see this information — the rest of the "
                                     "application does not depend on it.")
                          .arg(command.program));
        return;
    }

    emit started(command.commandLine());
    m_process->setProgram(path);
    m_process->setArguments(command.args);
    m_process->start();
}

void ToolRunner::cancel()
{
    if (m_process->state() == QProcess::NotRunning)
        return;
    m_process->kill();
    m_process->waitForFinished(500);
}

void ToolRunner::handleFinished(int exitCode, QProcess::ExitStatus status)
{
    const QString output = QString::fromUtf8(m_process->readAll());
    if (status == QProcess::CrashExit) {
        emit finished(output, false, QStringLiteral("%1 terminated unexpectedly.")
                                         .arg(m_current.program));
        return;
    }

    if (exitCode != 0) {
        QString hint = QStringLiteral("%1 exited with status %2.")
                           .arg(m_current.program)
                           .arg(exitCode);
        if (m_current.needsRoot && !runningAsRoot()) {
            hint += QStringLiteral("\n\nThis command needs root privileges. Run the application "
                                   "with sudo to see its output.");
        }
        emit finished(output, false, hint);
        return;
    }

    if (output.trimmed().isEmpty()) {
        emit finished(output, true,
                      QStringLiteral("%1 produced no output for this device.")
                          .arg(m_current.program));
        return;
    }
    emit finished(output, true, {});
}
