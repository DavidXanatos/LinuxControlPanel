#pragma once

#include <QString>

#include <sys/types.h>

//
// Who is behind this process. Run as root through pkexec or sudo, the
// desktop's user is still the one whose home, settings and account matter:
// pkexec says so in PKEXEC_UID, sudo in SUDO_UID. Those are believed only
// when running as root -- for anyone else they are just variables.
//
namespace Lcp {

bool isRoot();
/// The desktop user's uid: ours, or as root the one who elevated.
uid_t desktopUid();
QString desktopUserName();
QString desktopHome();
/// pkexec is there to restart with (and we are not root already).
bool canElevate();
/// As root, a file or folder made in the desktop user's home is given to
/// them (owner and group of the home); otherwise nothing to do.
void giveToDesktopUser(const QString &path);
/// Makes \a dir and its missing parents, each given to the desktop user
/// when it lies in their home.
bool makePathForDesktopUser(const QString &dir);

} // namespace Lcp
