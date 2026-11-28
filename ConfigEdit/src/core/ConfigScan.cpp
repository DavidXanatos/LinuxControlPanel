#include "core/ConfigScan.h"
#include "lcp/Elevation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <dirent.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr qint64 kMaxSize = 2 * 1024 * 1024;
constexpr int kMaxDepth = 12;
constexpr int kMaxVisited = 250000;

struct Walk
{
    const ConfigScan::Root &root;
    const std::atomic_bool *cancel;
    ConfigScan::Result &out;
    ConfigScan::Mode mode = ConfigScan::Mode::Broad;
    const PackageDb::Db *db = nullptr;

    /// In the sure mode, a package's file in /etc that it does not declare
    /// as configuration (a script, data) is left out.
    bool packageNonConfig(const QString &path) const
    {
        return mode == ConfigScan::Mode::Packages && db && db->available() && path.startsWith(QLatin1String("/etc/"))
               && db->owned.contains(path) && !db->conffiles.contains(path);
    }
};

ConfigScan::Entry makeEntry(const QString &path, bool readable, bool dir)
{
    ConfigScan::Entry e;
    e.path = path;
    e.readable = readable;
    e.dir = dir;
    return e;
}

/// The sure mode's names: only what says "configuration" beyond doubt.
bool strictName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("(\\.(conf|ini|cfg|cnf)|^config)$"), QRegularExpression::CaseInsensitiveOption);
    return re.match(name).hasMatch();
}

/// Dotfiles every Unix knows, in the home folder itself.
bool knownDotfile(const QString &name)
{
    static const QSet<QString> names{
        QStringLiteral(".bashrc"), QStringLiteral(".bash_profile"), QStringLiteral(".bash_logout"), QStringLiteral(".bash_aliases"),
        QStringLiteral(".profile"), QStringLiteral(".zshrc"), QStringLiteral(".zshenv"), QStringLiteral(".zprofile"),
        QStringLiteral(".zlogin"), QStringLiteral(".zlogout"), QStringLiteral(".inputrc"), QStringLiteral(".gitconfig"),
        QStringLiteral(".vimrc"), QStringLiteral(".nanorc"), QStringLiteral(".tmux.conf"), QStringLiteral(".screenrc"),
        QStringLiteral(".Xresources"), QStringLiteral(".Xdefaults"), QStringLiteral(".xprofile"), QStringLiteral(".xsessionrc"),
        QStringLiteral(".xinitrc"), QStringLiteral(".gtkrc-2.0"), QStringLiteral(".pam_environment"),
        QStringLiteral(".selected_editor"), QStringLiteral(".wgetrc"), QStringLiteral(".curlrc"), QStringLiteral(".npmrc"),
        QStringLiteral(".pythonrc"), QStringLiteral(".editorconfig"), QStringLiteral(".gitignore_global"),
    };
    return names.contains(name);
}

/// Files whose place alone makes them configuration in the sure mode.
bool knownPlace(const QString &path)
{
    return (path.contains(QLatin1String("/.local/share/applications/")) && path.endsWith(QLatin1String(".desktop")))
           || path.endsWith(QLatin1String("/.ssh/config")) || path.endsWith(QLatin1String("/.ssh/authorized_keys"))
           || path.endsWith(QLatin1String("/.subversion/servers"));
}

bool historyOrLog(const QString &name)
{
    static const QRegularExpression re(
        QStringLiteral("(history|hsts|-errors|\\.log|\\.old|\\.bak|\\.swp|\\.lock|\\.pid|lesshst|viminfo|"
                       "\\.sqlite|\\.db|-journal|\\.cache|recently-used|\\.xbel|Xauthority|ICEauthority|"
                       "sudo_as_admin_successful|\\.dmrc)$"),
        QRegularExpression::CaseInsensitiveOption);
    // Pictures, archives and keys are not settings either.
    static const QRegularExpression other(
        QStringLiteral("(\\.(png|jpe?g|gif|svg|svgz|ico|bmp|webp|xpm|tiff?|ttf|otf|gz|xz|zst|bz2|zip|pem|crt|der|key|gpg|asc)$|"
                       "^\\.face(\\.icon)?$|^ssh_host_.*_key$)"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(name).hasMatch() || other.match(name).hasMatch() || name.contains(QLatin1String("history"), Qt::CaseInsensitive);
}

void walk(Walk &w, const QString &dir, int depth, bool anyText)
{
    if (depth > kMaxDepth || (w.cancel && w.cancel->load()))
        return;
    DIR *d = ::opendir(QFile::encodeName(dir).constData());
    if (!d) {
        if (depth > 0)
            w.out.files << makeEntry(dir, false, true);
        return;
    }
    QStringList subdirs;
    while (dirent *e = ::readdir(d)) {
        const QString name = QFile::decodeName(e->d_name);
        if (name == QLatin1String(".") || name == QLatin1String(".."))
            continue;
        if (++w.out.visited > kMaxVisited) {
            w.out.truncated = true;
            break;
        }
        if (depth == 0 && w.root.hiddenOnly && !name.startsWith(u'.'))
            continue;
        const QString path = dir == QLatin1String("/") ? u'/' + name : dir + u'/' + name;
        struct stat st;
        // lstat: a symlinked folder is not followed (loops, /etc/alternatives,
        // whole trees elsewhere); a symlinked file is, to see what it is.
        if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (!ConfigScan::skippedDir(name, path))
                subdirs << path;
            continue;
        }
        if (S_ISLNK(st.st_mode)) {
            struct stat target;
            if (::stat(QFile::encodeName(path).constData(), &target) != 0 || !S_ISREG(target.st_mode))
                continue;
            st = target;
        } else if (!S_ISREG(st.st_mode)) {
            continue;
        }
        if (st.st_size > kMaxSize || historyOrLog(name) || w.packageNonConfig(path))
            continue;
        bool nameSays;
        if (w.root.strict) {
            // Sure mode in a home folder: known dotfiles at the top, else a
            // name or place that leaves no doubt.
            nameSays = depth == 0 ? knownDotfile(name) || strictName(name) : strictName(name) || knownPlace(path);
            if (!nameSays && (!anyText || depth == 0))
                continue;
        } else {
            nameSays = ConfigScan::configLikeName(name);
            if (!anyText && !nameSays && !(depth == 0 && w.root.hiddenOnly))
                continue;
        }
        if (::access(QFile::encodeName(path).constData(), R_OK) != 0) {
            // Cannot look inside: listed (locked) when its place says config.
            w.out.files << makeEntry(path, false, false);
            continue;
        }
        if (!ConfigScan::looksText(path, st.st_size))
            continue;
        if (st.st_size == 0 && !nameSays && !ConfigScan::configLikeName(name))
            continue; // an empty marker file
        w.out.files << makeEntry(path, true, false);
    }
    ::closedir(d);
    for (const QString &sub : std::as_const(subdirs)) {
        // ~/.config and its likes: everything in them is configuration.
        const QString name = sub.section(u'/', -1);
        // (In the sure mode only ~/.config -- XDG's -- and drop-in folders:
        // ~/.ssh also holds known_hosts, which is data.)
        const bool configDir = w.root.strict
                                   ? anyText || name == QLatin1String(".config") || (name.endsWith(QLatin1String(".d")) && depth > 0)
                                   : anyText || name == QLatin1String(".config") || name == QLatin1String("config")
                                         || name == QLatin1String("etc") || name == QLatin1String(".ssh")
                                         || name.endsWith(QLatin1String(".d"));
        walk(w, sub, depth + 1, configDir);
    }
}

} // namespace

bool ConfigScan::configLikeName(const QString &fileName)
{
    static const QRegularExpression ext(
        QStringLiteral("\\.(conf|cfg|cnf|config|ini|rc|json|jsonc|json5|yaml|yml|toml|xml|plist|desktop|service|timer|"
                       "socket|mount|automount|target|path|slice|network|netdev|link|list|sources|properties|prefs|"
                       "env|kdl|lua|vim|el|ron|theme|colors|colorscheme|kksrc|profile|rules|repo|policy|"
                       "pkla|preset|xinputrc|layout|keytab|pam|override)$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression names(
        QStringLiteral("^(\\.?[a-z0-9_.-]*rc|config|settings|preferences|prefs\\.js|user\\.js|kdeglobals|"
                       "mimeapps\\.list|user-dirs\\.dirs|user-dirs\\.locale|\\.profile|\\.bash_profile|"
                       "\\.bash_logout|\\.bash_aliases|\\.zshenv|\\.zprofile|\\.xprofile|\\.xsession|"
                       "\\.xsessionrc|\\.Xresources|\\.Xdefaults|\\.gitconfig|\\.gitignore|\\.selected_editor|"
                       "authorized_keys|known_hosts|environment|\\.pam_environment|monitors\\.xml|"
                       "\\.?[a-z0-9_-]*\\.conf)$"),
        QRegularExpression::CaseInsensitiveOption);
    return ext.match(fileName).hasMatch() || names.match(fileName).hasMatch();
}

bool ConfigScan::skippedDir(const QString &dirName, const QString &path)
{
    static const QSet<QString> names{
        QStringLiteral(".git"), QStringLiteral(".svn"), QStringLiteral(".hg"), QStringLiteral("node_modules"),
        QStringLiteral("__pycache__"), QStringLiteral(".cache"), QStringLiteral("cache"), QStringLiteral("Cache"),
        QStringLiteral("caches"), QStringLiteral("CacheStorage"), QStringLiteral("Code Cache"), QStringLiteral("GPUCache"),
        QStringLiteral("GrShaderCache"), QStringLiteral("ShaderCache"), QStringLiteral("DawnCache"),
        QStringLiteral("Service Worker"), QStringLiteral("IndexedDB"), QStringLiteral("Local Storage"),
        QStringLiteral("Session Storage"), QStringLiteral("blob_storage"), QStringLiteral("storage"),
        QStringLiteral("Trash"), QStringLiteral("baloo"), QStringLiteral("drive_c"), QStringLiteral("dosdevices"),
        QStringLiteral("icons"), QStringLiteral("fonts"), QStringLiteral("Steam"), QStringLiteral(".steam"),
        QStringLiteral("steamapps"), QStringLiteral("crashes"), QStringLiteral("Crash Reports"),
        QStringLiteral("datareporting"), QStringLiteral("thumbnails"), QStringLiteral("logs"), QStringLiteral("log"),
        QStringLiteral("sessionstore-backups"), QStringLiteral("minidumps"), QStringLiteral("extensions"),
        QStringLiteral("Extensions"), QStringLiteral("site-packages"), QStringLiteral("dist-packages"),
        QStringLiteral(".npm"), QStringLiteral(".cargo"), QStringLiteral(".rustup"), QStringLiteral(".m2"),
        QStringLiteral(".gradle"), QStringLiteral(".nuget"), QStringLiteral(".vscode-server"),
        QStringLiteral("lost+found"), QStringLiteral("akonadi"), QStringLiteral("Trash-1000"),
        QStringLiteral("packages"), QStringLiteral("releases"), QStringLiteral("marketplaces"),
        QStringLiteral("mime"), QStringLiteral("libkunitconversion"),
    };
    if (names.contains(dirName))
        return true;
    // systemd's enablement links (*.wants/x.service -> the unit itself): not
    // files of their own, and saving through one would write the package's.
    if (dirName.endsWith(QLatin1String(".wants")) || dirName.endsWith(QLatin1String(".requires"))
        || dirName.endsWith(QLatin1String(".upholds")))
        return true;
    // Thousands of certificates, not settings; and the package database.
    static const QStringList paths{QStringLiteral("/etc/ssl/certs"), QStringLiteral("/etc/ca-certificates"),
                                   QStringLiteral("/etc/brltty"), QStringLiteral("/etc/fonts/conf.d")};
    if (paths.contains(path))
        return true;
    // Symlink farms pointing at programs and init scripts.
    static const QRegularExpression farms(QStringLiteral("^/etc/(alternatives|rc[0-6S]\\.d)$"));
    if (farms.match(path).hasMatch())
        return true;
    if (path.endsWith(QLatin1String("/.claude/plugins")) || path.endsWith(QLatin1String("/.claude/projects"))
        || path.endsWith(QLatin1String("/.claude/skills")) || path.endsWith(QLatin1String("/.claude/sessions"))
        || path.endsWith(QLatin1String("/.local/share/systemd/timers")))
        return true;
    // Wine prefixes and flatpak/snap trees hold whole systems.
    if (path.contains(QLatin1String("/.local/share/flatpak")))
        return true;
    // ~/.var/app/<id>/: only its config folder.
    static const QRegularExpression flatpakApp(QStringLiteral("/\\.var/app/[^/]+/(?!config)[^/]+$"));
    return flatpakApp.match(path).hasMatch();
}

bool ConfigScan::looksText(const QString &path, qint64 size)
{
    if (size > kMaxSize)
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(4096);
    return !head.contains('\0');
}

QString ConfigScan::desktopHome()
{
    return Lcp::desktopHome();
}

bool ConfigScan::isRoot()
{
    return Lcp::isRoot();
}

ConfigScan::Root ConfigScan::Root::make(const QString &path, const QString &label, bool anyText, bool hiddenOnly,
                                       const QString &group)
{
    Root r;
    r.path = path;
    r.label = label;
    r.anyText = anyText;
    r.hiddenOnly = hiddenOnly;
    r.group = group;
    return r;
}

namespace {

/// A home folder in the sure mode: everything in XDG's ~/.config (and
/// flatpak apps' config folders); elsewhere in its hidden places only names
/// that leave no doubt (*.conf, *.ini, *.cfg, config), the user's start-menu
/// entries, ~/.ssh/config; at its top the dotfiles every Unix knows.
void sureHome(ConfigScan::Root &r)
{
    r.strict = true;
    r.anyText = false;
    r.hiddenOnly = true;
}

} // namespace

QList<ConfigScan::Root> ConfigScan::defaultRoots(Mode mode)
{
    QList<Root> roots;
    const QString home = desktopHome();
    const QString me = Lcp::desktopUserName();
    const auto homeRoot = [mode](const QString &path, const QString &label, const QString &group) {
        Root r = Root::make(path, label, false, true, group);
        if (mode == Mode::Packages)
            sureHome(r);
        return r;
    };
    roots << homeRoot(home, QStringLiteral("Current User (%1)").arg(me), QString());

    const QString system = QStringLiteral("System");
    roots << Root::make(QStringLiteral("/etc"), QStringLiteral("/etc"), true, false, system);
    Root boot = Root::make(QStringLiteral("/boot"), QStringLiteral("/boot (boot loader)"), true, false, system);
    boot.only = QStringList{QStringLiteral("grub/grub.cfg"), QStringLiteral("grub/custom.cfg"), QStringLiteral("grub/grubenv"),
                            QStringLiteral("efi/loader"), QStringLiteral("efi/EFI/debian/grub.cfg")};
    boot.optional = true;
    roots << boot;
    Root local = Root::make(QStringLiteral("/usr/local/etc"), QStringLiteral("/usr/local/etc (software built here)"), true, false, system);
    local.optional = true;
    roots << local;
    Root spool = Root::make(QStringLiteral("/var/spool/cron"), QStringLiteral("/var/spool/cron (users' crontabs)"), true, false, system);
    spool.only = QStringList{QStringLiteral("crontabs")};
    spool.optional = true;
    roots << spool;

    Root defaults = Root::make(QStringLiteral("/usr"), QStringLiteral("Defaults (packages, read-only)"), true, false);
    defaults.readOnly = true;
    defaults.optional = true;
    for (const char *rel : {"lib/systemd/system", "lib/systemd/user", "lib/systemd/network", "lib/systemd/system-preset",
                            "lib/systemd/user-preset", "lib/systemd/journald.conf.d", "lib/systemd/logind.conf.d",
                            "lib/sysctl.d", "lib/tmpfiles.d", "lib/sysusers.d", "lib/modprobe.d", "lib/modules-load.d",
                            "lib/binfmt.d", "lib/environment.d", "lib/udev/rules.d", "lib/NetworkManager/conf.d",
                            "lib/sddm/sddm.conf.d", "lib/os-release", "share/X11/xorg.conf.d", "share/polkit-1/rules.d",
                            "share/polkit-1/actions", "share/dbus-1/system.conf", "share/dbus-1/session.conf",
                            "share/dbus-1/system.d", "share/dbus-1/session.d", "share/applications", "share/xsessions",
                            "share/wayland-sessions", "share/fontconfig/conf.avail"})
        defaults.only << QLatin1String(rel);
    roots << defaults;

    // Users: the current user under their name too, as HKEY_USERS lists the
    // hive behind HKEY_CURRENT_USER; as root every other account as well.
    const QString users = QStringLiteral("Users");
    roots << homeRoot(home, QStringLiteral("%1 (%2)").arg(me, home), users);
    if (isRoot()) {
        QStringList seen{home};
        setpwent();
        while (const passwd *pw = ::getpwent()) {
            const QString dir = QFile::decodeName(pw->pw_dir);
            const bool person = pw->pw_uid >= 1000 && pw->pw_uid < 65534;
            if ((pw->pw_uid != 0 && !person) || seen.contains(dir) || !QFileInfo(dir).isDir() || dir == QLatin1String("/"))
                continue;
            seen << dir;
            roots << homeRoot(dir, QStringLiteral("%1 (%2)").arg(QFile::decodeName(pw->pw_name), dir), users);
        }
        endpwent();
    }
    return roots;
}

ConfigScan::Result ConfigScan::scan(const Root &root, Mode mode, const PackageDb::Db *db, const std::atomic_bool *cancel)
{
    Result out;
    out.root = root;
    Walk w{root, cancel, out, mode, db};
    QString start = root.path;
    while (start.size() > 1 && start.endsWith(u'/'))
        start.chop(1);
    if (root.only.isEmpty()) {
        walk(w, start, 0, root.anyText);
    } else {
        QSet<QString> locked;
        for (const QString &rel : root.only) {
            const QString path = start + u'/' + rel;
            // A folder on the way this user may not enter: shown locked, once.
            QString up = start;
            bool blocked = false;
            for (const QString &part : rel.split(u'/', Qt::SkipEmptyParts)) {
                if (::access(QFile::encodeName(up).constData(), X_OK) != 0) {
                    blocked = true;
                    break;
                }
                up += u'/' + part;
                if (up == path)
                    break;
            }
            if (blocked) {
                if (!locked.contains(up) && up != start)
                    out.files << makeEntry(up, false, true);
                locked.insert(up);
                continue;
            }
            const QFileInfo fi(path);
            if (fi.isDir() && !fi.isSymLink()) {
                walk(w, path, 1, root.anyText);
            } else if (fi.isFile()) {
                if (!fi.isReadable())
                    out.files << makeEntry(path, false, false);
                else if (looksText(path, fi.size()))
                    out.files << makeEntry(path, true, false);
            }
        }
    }
    // The links between package defaults and their customizations, and what
    // the package manager says about each file.
    for (Entry &e : out.files) {
        if (e.dir)
            continue;
        if (db)
            e.state = PackageDb::stateOf(*db, e.path, &e.package);
        if (root.readOnly)
            e.related = customizationsOf(e.path).join(QStringLiteral(", "));
        else
            e.related = vendorFor(e.path);
    }
    std::sort(out.files.begin(), out.files.end(), [](const Entry &a, const Entry &b) { return a.path < b.path; });
    return out;
}

namespace {

struct Mapping
{
    const char *vendor;
    const char *custom; // "~/" = the desktop user's home
};

// Where each kind of package default is overridden.
const Mapping kMappings[] = {
    {"/usr/lib/systemd/", "/etc/systemd/"},
    {"/usr/lib/udev/rules.d/", "/etc/udev/rules.d/"},
    {"/usr/lib/udev/hwdb.d/", "/etc/udev/hwdb.d/"},
    {"/usr/lib/NetworkManager/conf.d/", "/etc/NetworkManager/conf.d/"},
    {"/usr/lib/sysctl.d/", "/etc/sysctl.d/"},
    {"/usr/lib/tmpfiles.d/", "/etc/tmpfiles.d/"},
    {"/usr/lib/sysusers.d/", "/etc/sysusers.d/"},
    {"/usr/lib/modprobe.d/", "/etc/modprobe.d/"},
    {"/usr/lib/modules-load.d/", "/etc/modules-load.d/"},
    {"/usr/lib/binfmt.d/", "/etc/binfmt.d/"},
    {"/usr/lib/environment.d/", "/etc/environment.d/"},
    {"/usr/lib/sddm/sddm.conf.d/", "/etc/sddm.conf.d/"},
    {"/usr/share/X11/xorg.conf.d/", "/etc/X11/xorg.conf.d/"},
    {"/usr/share/polkit-1/rules.d/", "/etc/polkit-1/rules.d/"},
    {"/usr/share/dbus-1/system.d/", "/etc/dbus-1/system.d/"},
    {"/usr/share/dbus-1/session.d/", "/etc/dbus-1/session.d/"},
    {"/usr/share/fontconfig/conf.avail/", "/etc/fonts/conf.d/"},
    {"/usr/share/applications/", "~/.local/share/applications/"},
};

QString customPrefix(const Mapping &m)
{
    const QString c = QLatin1String(m.custom);
    return c.startsWith(QLatin1String("~/")) ? ConfigScan::desktopHome() + c.mid(1) : c;
}

const QRegularExpression &unitRe()
{
    // /usr/lib/systemd/system/foo.service, .../user/bar@.timer
    static const QRegularExpression re(QStringLiteral("^/usr/lib/systemd/(system|user)/([^/]+\\.(service|socket|timer|"
                                                      "path|mount|automount|swap|target|slice|scope))$"));
    return re;
}

} // namespace

bool ConfigScan::isVendorDefault(const QString &path)
{
    return (path.startsWith(QLatin1String("/usr/lib/")) || path.startsWith(QLatin1String("/usr/share/")))
           && !path.startsWith(QLatin1String("/usr/local/"));
}

QString ConfigScan::customizeTarget(const QString &vendorPath)
{
    for (const Mapping &m : kMappings) {
        const QString v = QLatin1String(m.vendor);
        if (vendorPath.startsWith(v))
            return customPrefix(m) + vendorPath.mid(v.size());
    }
    return QString();
}

QString ConfigScan::unitDropIn(const QString &vendorPath)
{
    const auto m = unitRe().match(vendorPath);
    return m.hasMatch() ? QStringLiteral("/etc/systemd/%1/%2.d/override.conf").arg(m.captured(1), m.captured(2)) : QString();
}

QStringList ConfigScan::customizationsOf(const QString &vendorPath)
{
    QStringList out;
    const QString copy = customizeTarget(vendorPath);
    if (!copy.isEmpty() && QFileInfo(copy).isFile())
        out << copy;
    const QString dropIn = unitDropIn(vendorPath);
    if (!dropIn.isEmpty()) {
        const QDir dir(QFileInfo(dropIn).absolutePath());
        for (const QString &f : dir.entryList({QStringLiteral("*.conf")}, QDir::Files, QDir::Name))
            out << dir.filePath(f);
    }
    return out;
}

QString ConfigScan::vendorFor(const QString &path)
{
    // A drop-in: /etc/systemd/system/foo.service.d/x.conf
    static const QRegularExpression dropIn(QStringLiteral("^/etc/systemd/(system|user)/([^/]+)\\.d/[^/]+\\.conf$"));
    if (const auto m = dropIn.match(path); m.hasMatch()) {
        const QString v = QStringLiteral("/usr/lib/systemd/%1/%2").arg(m.captured(1), m.captured(2));
        return QFileInfo::exists(v) ? v : QString();
    }
    for (const Mapping &m : kMappings) {
        const QString c = customPrefix(m);
        if (path.startsWith(c)) {
            const QString v = QLatin1String(m.vendor) + path.mid(c.size());
            if (QFileInfo(v).isFile())
                return v;
        }
    }
    return QString();
}
