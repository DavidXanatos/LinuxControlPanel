#include "lcp/RootRestart.h"

#include "lcp/Elevation.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char **environ;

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

    // pkexec starts the program with a clean environment: hand back what a
    // window needs to reach the desktop and look like the user's, through env
    // (by its full path: older pkexec versions want one).
    const QString envTool = QStandardPaths::findExecutable(QStringLiteral("env"), {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
    QStringList args{envTool.isEmpty() ? QStringLiteral("/usr/bin/env") : envTool};
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString display = env.value(QStringLiteral("DISPLAY"));
    if (!display.isEmpty()) {
        args << QStringLiteral("DISPLAY=") + display;
        // Without XAUTHORITY, Xlib reads ~/.Xauthority -- root's own, which
        // has no key for this display (Raspberry Pi OS, many X11 logins):
        // the root window could not open and authentication seemed refused.
        QString xauth = env.value(QStringLiteral("XAUTHORITY"));
        if (xauth.isEmpty() && QFileInfo::exists(Lcp::desktopHome() + QStringLiteral("/.Xauthority")))
            xauth = Lcp::desktopHome() + QStringLiteral("/.Xauthority");
        if (!xauth.isEmpty())
            args << QStringLiteral("XAUTHORITY=") + xauth;
    }
    // Root has no runtime directory of its own: the Wayland socket by its full path.
    const QString wayland = env.value(QStringLiteral("WAYLAND_DISPLAY"));
    const QString runtime = env.value(QStringLiteral("XDG_RUNTIME_DIR"));
    if (!wayland.isEmpty())
        args << QStringLiteral("WAYLAND_DISPLAY=")
                    + (wayland.startsWith(u'/') || runtime.isEmpty() ? wayland : runtime + u'/' + wayland);
    // The desktop's markers (without KDE_FULL_SESSION and KDE_SESSION_VERSION
    // Qt does not load the KDE theme), where icon themes are, scaling, cursor
    // and language.
    for (const char *name : {"XDG_SESSION_TYPE", "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION",
                             "XDG_DATA_DIRS", "XDG_CONFIG_DIRS", "KDE_FULL_SESSION", "KDE_SESSION_VERSION",
                             "KDE_APPLICATIONS_AS_SCOPE", "GNOME_DESKTOP_SESSION_ID", "QT_QPA_PLATFORM",
                             "QT_QPA_PLATFORMTHEME", "QT_STYLE_OVERRIDE", "QT_SCALE_FACTOR", "QT_SCREEN_SCALE_FACTORS",
                             "QT_AUTO_SCREEN_SCALE_FACTOR", "QT_ENABLE_HIGHDPI_SCALING", "GDK_SCALE", "GDK_DPI_SCALE",
                             "GTK_THEME", "XCURSOR_THEME", "XCURSOR_SIZE", "LANG", "LANGUAGE", "LC_ALL", "LC_MESSAGES"}) {
        const QString value = env.value(QLatin1String(name));
        if (!value.isEmpty())
            args << QLatin1String(name) + u'=' + value;
    }
    args << QCoreApplication::applicationFilePath() << extraArgs
         << QStringLiteral("--") + optionName() << m_dir->filePath(QStringLiteral("ready"));

    // Our own child (not QProcess::startDetached's grandchild), so that
    // waitpid() tells why pkexec ended: 126 the dialog was dismissed, 127 not
    // authorised, anything else the root instance itself failed to start.
    QList<QByteArray> storage{QFile::encodeName(pkexec)};
    for (const QString &a : args)
        storage << QFile::encodeName(a);
    std::vector<char *> argv;
    for (QByteArray &b : storage)
        argv.push_back(b.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    if (::posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0) {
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
                // pkexec became the root instance in place and runs on; it
                // outlives this one, which closes now.
                m_timer->stop();
                m_pid = 0;
                emit succeeded();
                return;
            }
            int status = 0;
            const pid_t r = ::waitpid(pid_t(m_pid), &status, WNOHANG);
            if (r == 0 || (r < 0 && errno == EINTR))
                return; // still asking, or the root window still coming up
            m_timer->stop();
            m_pid = 0;
            m_dir.reset();
            const int code = r > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            if (code == 126)
                emit failed(QStringLiteral("authentication was cancelled"));
            else if (code == 127)
                emit failed(QStringLiteral("not authorised, or no authentication agent is running"));
            else if (r > 0 && WIFSIGNALED(status))
                emit failed(QStringLiteral("the root instance crashed (signal %1) before its window opened").arg(WTERMSIG(status)));
            else
                emit failed(QStringLiteral("the root instance ended (exit code %1) before its window opened; "
                                           "it may not reach the display").arg(code));
        });
    }
    m_timer->start();
}
