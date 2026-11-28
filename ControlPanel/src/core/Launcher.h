#pragma once

#include "lcp/Components.h"

#include <QString>
#include <QStringList>

//
// Starting the suite's tools, and putting them into the desktop's start menu.
//
namespace Launcher {

/// The tool's program: next to the Control Panel (the suite's Bin folder),
/// else on PATH; "" when it is not there.
QString programPath(const Lcp::Component &component);

/// Starts it detached; \a error says why not.
bool start(const Lcp::Component &component, QString *error);

/// The component a Windows name, a title or a keyword names exactly
/// ("services.msc", "regedit", "Task Scheduler"); nullptr when none does.
const Lcp::Component *byCommand(const QString &text);
/// Every component \a text matches (title, Windows name, description,
/// keywords), best first.
QList<const Lcp::Component *> search(const QString &text);

// Start menu: desktop entries in the desktop user's
// ~/.local/share/applications, marked X-LinuxCP=true so they can be found
// and taken out again; icons the theme lacks go to ~/.local/share/icons.
QString applicationsFolder();
/// The entries this would write (programs found), and whether they are there.
QStringList menuEntries();
bool inStartMenu();
bool addToStartMenu(QString *error);
bool removeFromStartMenu(QString *error);

} // namespace Launcher
