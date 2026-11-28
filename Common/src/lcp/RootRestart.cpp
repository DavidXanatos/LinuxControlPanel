#include "lcp/RootRestart.h"

#include "lcp/Elevation.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cerrno>
#include <csignal>
#include <unistd.h>

namespace {
QString pkexecPath()
{
    return QStandardPaths::findExecutable(QStringLiteral("pkexec"),
                                          {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
}
} // namespace

RootRestart::RootRestart(QObject *parent)
    : QObject(parent)
{
}

RootRestart::~RootRestart() = default;

bool RootRestart::possible()
{
    return Lcp::canElevate();
}

void RootRestart::signalReady(const QString &file)
{
    QFile f(file);
    if (f.open(QIODevice::WriteOnly))
        f.write("ready\n");
}

void RootRestart::start(const QStringList &extraArgs)
{
    if (m_pid != 0)
        return; // one at a time: the authentication dialog is up
    const QString pkexec = pkexecPath();
    if (pkexec.isEmpty()) {
        emit failed(QStringLiteral("pkexec (polkit) is not installed."));
        return;
    }
    m_dir = std::make_unique<QTemporaryDir>();
    if (!m_dir->isValid()) {
        m_dir.reset();
        emit failed(QStringLiteral("no temporary folder to hand over in"));
        return;
    }

    QStringList args{QStringLiteral("env")};
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"DISPLAY", "XAUTHORITY", "XDG_CURRENT_DESKTOP", "XDG_SESSION_TYPE",
                             "KDE_FULL_SESSION", "KDE_SESSION_VERSION", "DESKTOP_SESSION",
                             "QT_QPA_PLATFORMTHEME", "QT_SCALE_FACTOR", "QT_SCREEN_SCALE_FACTORS",
                             "LANG", "LANGUAGE", "LC_ALL", "LC_MESSAGES"}) {
        const QString value = env.value(QLatin1String(name));
        if (!value.isEmpty())
            args << QLatin1String(name) + u'=' + value;
    }
    // Root has no runtime directory of its own: the Wayland socket by its full path.
    const QString wayland = env.value(QStringLiteral("WAYLAND_DISPLAY"));
    const QString runtime = env.value(QStringLiteral("XDG_RUNTIME_DIR"));
    if (!wayland.isEmpty())
        args << QStringLiteral("WAYLAND_DISPLAY=")
                    + (wayland.startsWith(u'/') || runtime.isEmpty() ? wayland : runtime + u'/' + wayland);
    args << QCoreApplication::applicationFilePath() << extraArgs
         << QStringLiteral("--") + optionName() << m_dir->filePath(QStringLiteral("ready"));

    qint64 pid = 0;
    if (!QProcess::startDetached(pkexec, args, QString(), &pid)) {
        m_dir.reset();
        emit failed(QStringLiteral("pkexec could not be started"));
        return;
    }
    m_pid = pid;
    emit waiting();

    if (!m_timer) {
        m_timer = new QTimer(this);
        m_timer->setInterval(250);
        connect(m_timer, &QTimer::timeout, this, [this] {
            if (m_dir && QFile::exists(m_dir->filePath(QStringLiteral("ready")))) {
                m_timer->stop();
                m_pid = 0;
                emit succeeded();
                return;
            }
            // pkexec gone without the file: cancelled, refused, or the root
            // instance did not come up.
            if (::kill(pid_t(m_pid), 0) != 0 && errno == ESRCH) {
                m_timer->stop();
                m_pid = 0;
                m_dir.reset();
                emit failed(QStringLiteral("authentication was cancelled or refused"));
            }
        });
    }
    m_timer->start();
}
