#pragma once

#include "core/PackageDb.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

//
// Finds the configuration files under a set of roots: /etc, the home folder
// (its hidden entries -- where programs keep their settings), root's home
// when running as root, and folders the user added. Only what is a config
// file shows, and only folders that lead to one.
//
// What counts:
//   - under /etc and ~/.config (and added roots): every text file
//   - in the home folder's other hidden places: text files whose name says
//     configuration (*.conf, *.ini, *rc, config, settings.json, ...)
// Never: caches, browser and Wine data, version-control folders, Trash,
// history and log files, binaries, files over 2 MB.
//
namespace ConfigScan {

/// How sure "configuration" has to be.
enum class Mode {
    /// What the package manager declares (plus /etc files no package owns),
    /// XDG ~/.config, and a fixed list of well-known places and dotfiles.
    Packages,
    /// Every text file in /etc and ~/.config, and everything elsewhere whose
    /// name suggests configuration: finds more, and some that are not.
    Broad,
};

struct Root
{
    QString path;            // "/etc"
    QString label;           // "/etc"
    bool anyText = true;     // every text file counts (else: config-like names)
    bool hiddenOnly = false; // at its top level only hidden entries (a home folder)
    QString group;           // shown under this node ("System", "Users"), "" = under Computer
    QStringList only;        // just these files/folders below path ("" = all of it)
    bool readOnly = false;   // package defaults: shown, never written
    bool optional = false;   // left out of the tree when nothing is found
    bool strict = false;     // a home folder in the sure mode (see sureHome)

    static Root make(const QString &path, const QString &label, bool anyText, bool hiddenOnly,
                     const QString &group = QString());
};

struct Entry
{
    QString path;            // absolute
    bool readable = true;    // false: exists but this user cannot read it
    bool dir = false;        // a folder this user cannot list (shown locked)
    /// For a package default: its customization in /etc (or ~) when there is
    /// one; for a file in /etc: the package default it customizes.
    QString related;
    PackageDb::State state = PackageDb::State::Unknown;
    QString package;
};

struct Result
{
    Root root;
    QList<Entry> files;      // sorted by path
    int visited = 0;         // entries looked at
    bool truncated = false;  // stopped at the limit
};

/// The default roots, as regedit's hives: Current User (the desktop user's
/// home, also when elevated through pkexec/sudo); System (/etc, /boot's
/// loader configuration, /usr/local/etc, the cron spool); Defaults (the
/// packages' own configuration in /usr/lib and /usr/share, read-only); and
/// Users -- the current user again under their name, as Windows shows its
/// hive under HKEY_USERS as well, and as root every other account.
QList<Root> defaultRoots(Mode mode = Mode::Packages);

/// Scans one root; \a cancel stops it early.
Result scan(const Root &root, Mode mode = Mode::Packages, const PackageDb::Db *db = nullptr,
            const std::atomic_bool *cancel = nullptr);

/// The name (not the path) says configuration: *.conf, *.ini, *rc, ...
bool configLikeName(const QString &fileName);
/// A folder never to enter (caches, .git, browser profiles' storage, ...).
bool skippedDir(const QString &dirName, const QString &path);
/// The first bytes hold no NUL and the file is not too big.
bool looksText(const QString &path, qint64 size);

// Package defaults and their customizations. A package's file in /usr/lib or
// /usr/share is replaced by every update; the same name in /etc overrides it
// (in ~/.local/share for .desktop entries), and systemd units also take
// drop-ins in /etc/systemd/<system|user>/<unit>.d/*.conf.

/// Under /usr/lib or /usr/share (not /usr/local): a package's own file.
bool isVendorDefault(const QString &path);
/// Where a copy of \a vendorPath overrides it ("" = no such place).
QString customizeTarget(const QString &vendorPath);
/// For a systemd unit: its drop-in override file ("" = not a unit).
QString unitDropIn(const QString &vendorPath);
/// The customizations of \a vendorPath that exist: the copy, the drop-ins.
QStringList customizationsOf(const QString &vendorPath);
/// The package default \a path customizes ("" = none).
QString vendorFor(const QString &path);

/// The home folder of the user behind this process (PKEXEC_UID / SUDO_UID
/// when elevated), and whether we are root.
QString desktopHome();
bool isRoot();

} // namespace ConfigScan
