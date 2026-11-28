#include "lcp/AppShell.h"

#include "lcp/RootRestart.h"

#include <QAction>
#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>
#include <QUrl>

void Lcp::setupApplication(const QString &name, const QString &desktopFile, const QString &organization, const QString &version)
{
    QCoreApplication::setApplicationName(name);
    QCoreApplication::setApplicationVersion(version);
    QCoreApplication::setOrganizationName(organization);
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
    QGuiApplication::setDesktopFileName(desktopFile);
    // Without a desktop's platform theme (a root window, a bare X server) Qt
    // knows no icon theme and draws almost none: take an installed one.
    const QString theme = QIcon::themeName();
    if (theme.isEmpty() || theme == QLatin1String("hicolor")) {
        for (const char *candidate : {"breeze", "Adwaita", "oxygen"}) {
            if (QFileInfo::exists(QStringLiteral("/usr/share/icons/%1/index.theme").arg(QLatin1String(candidate)))) {
                QIcon::setThemeName(QLatin1String(candidate));
                break;
            }
        }
    }
}

void Lcp::addElevatedReadyOption(QCommandLineParser &parser)
{
    // Internal: the file to create once the root instance's window is up.
    QCommandLineOption ready(RootRestart::optionName(), QStringLiteral("(internal)"), QStringLiteral("file"));
    ready.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(ready);
}

void Lcp::signalReadyIfAsked(const QCommandLineParser &parser, QWidget *window)
{
    if (!parser.isSet(RootRestart::optionName()))
        return;
    // Once the event loop has put the window on screen, not before.
    const QString file = parser.value(RootRestart::optionName());
    QTimer::singleShot(0, window, [file] { RootRestart::signalReady(file); });
}

QString Lcp::websiteUrl()
{
    return QStringLiteral("https://xanasoft.com");
}

QString Lcp::aboutFooter()
{
    return QStringLiteral("<p>Part of the LinuxControlPanel suite. <a href='%1'>xanasoft.com</a></p>").arg(websiteUrl());
}

QMenu *Lcp::addHelpMenu(QMainWindow *window, const QString &toolName, const std::function<void()> &about)
{
    QMenu *help = window->menuBar()->addMenu(QStringLiteral("&Help"));
    QAction *website = help->addAction(QStringLiteral("Visit &website (xanasoft.com)"), window,
                                       [] { QDesktopServices::openUrl(QUrl(websiteUrl())); });
    website->setStatusTip(QStringLiteral("Open %1 in the web browser").arg(websiteUrl()));
    help->addSeparator();
    help->addAction(QStringLiteral("About &Qt"), qApp, &QApplication::aboutQt);
    help->addAction(QStringLiteral("&About %1").arg(toolName), window, [about] { about(); });
    return help;
}

QIcon Lcp::themedIcon(const char *name, QStyle::StandardPixmap fallback)
{
    return QIcon::fromTheme(QLatin1String(name), QApplication::style()->standardIcon(fallback));
}
