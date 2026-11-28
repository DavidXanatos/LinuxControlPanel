#pragma once

#include <QIcon>
#include <QString>
#include <QStyle>

#include <functional>

class QCommandLineParser;
class QMainWindow;
class QMenu;
class QWidget;

//
// The parts every tool's window and main() have in common.
//
namespace Lcp {

/// Name, version, settings folder and desktop entry of this tool. The
/// organization decides where QSettings keeps its file (~/.config/<org>/).
void setupApplication(const QString &name, const QString &desktopFile,
                      const QString &organization = QStringLiteral("LinuxControlPanel"),
                      const QString &version = QStringLiteral("1.0.0"));

/// The hidden --elevated-ready option that "Restart as root" gives the root
/// instance; and, once its window is shown, telling the waiting instance.
void addElevatedReadyOption(QCommandLineParser &parser);
void signalReadyIfAsked(const QCommandLineParser &parser, QWidget *window);

/// Help: Visit website (xanasoft.com), ---, About Qt, About <tool>.
QMenu *addHelpMenu(QMainWindow *window, const QString &toolName, const std::function<void()> &about);

/// "Part of the LinuxControlPanel suite. xanasoft.com", for About boxes.
QString aboutFooter();
QString websiteUrl();

/// The theme's icon, or Qt's own when the theme has none.
QIcon themedIcon(const char *name, QStyle::StandardPixmap fallback);

} // namespace Lcp
