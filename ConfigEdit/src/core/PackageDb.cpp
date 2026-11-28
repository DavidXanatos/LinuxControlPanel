#include "core/PackageDb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool underEtc(const QString &path)
{
    return path.startsWith(QLatin1String("/etc/"));
}

QCryptographicHash::Algorithm hashFor(int rpmAlgo)
{
    switch (rpmAlgo) {
    case 2: return QCryptographicHash::Sha1;
    case 8: return QCryptographicHash::Sha256;
    case 9: return QCryptographicHash::Sha384;
    case 10: return QCryptographicHash::Sha512;
    case 11: return QCryptographicHash::Sha224;
    default: return QCryptographicHash::Md5;
    }
}

} // namespace

QString PackageDb::Db::name() const
{
    switch (kind) {
    case Kind::Dpkg: return QStringLiteral("dpkg");
    case Kind::Rpm: return QStringLiteral("RPM");
    case Kind::Pacman: return QStringLiteral("pacman");
    case Kind::None: break;
    }
    return QString();
}

void PackageDb::parseDpkgStatus(const QByteArray &status, Db &db)
{
    // Stanzas: "Package: x" ... "Conffiles:" then " /etc/a <md5>[ obsolete]".
    QString package;
    bool inConffiles = false;
    for (const QByteArray &line : status.split('\n')) {
        if (line.isEmpty()) {
            package.clear();
            inConffiles = false;
            continue;
        }
        if (line.startsWith("Package: ")) {
            package = QString::fromUtf8(line.mid(9)).trimmed();
            inConffiles = false;
        } else if (line.startsWith("Conffiles:")) {
            inConffiles = true;
        } else if (line.startsWith(' ') && inConffiles) {
            const QList<QByteArray> f = line.simplified().split(' ');
            // An obsolete conffile is one the package no longer ships.
            if (f.size() >= 2 && f.at(0).startsWith('/') && !f.contains("obsolete") && f.at(1) != "newconffile")
                db.conffiles.insert(QString::fromUtf8(f.at(0)), Conffile{package, f.at(1).toLower(), 1});
        } else {
            inConffiles = false;
        }
    }
}

void PackageDb::parseDpkgList(const QByteArray &list, Db &db)
{
    for (const QByteArray &line : list.split('\n')) {
        if (line.startsWith("/etc/"))
            db.owned.insert(QString::fromUtf8(line));
    }
}

void PackageDb::parseUcfHashfile(const QByteArray &hashfile, const QByteArray &registry, Db &db)
{
    QHash<QString, QString> owner;
    for (const QByteArray &line : registry.split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() == 2)
            owner.insert(QString::fromUtf8(f.at(1)), QString::fromUtf8(f.at(0)));
    }
    // "<md5>  /etc/samba/smb.conf": made by a package's script, tracked by ucf.
    for (const QByteArray &line : hashfile.split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() == 2 && f.at(1).startsWith('/')) {
            const QString path = QString::fromUtf8(f.at(1));
            if (!db.conffiles.contains(path)) {
                Conffile c{owner.value(path, QStringLiteral("a package")), f.at(0).toLower(), 1};
                c.generated = true;
                db.conffiles.insert(path, c);
            }
            db.owned.insert(path);
        }
    }
}

void PackageDb::parsePacmanFiles(const QString &package, const QByteArray &files, Db &db)
{
    // %FILES%: paths without the leading '/', folders ending in '/';
    // %BACKUP%: "etc/pacman.conf<TAB><md5>".
    enum { None, Files, Backup } section = None;
    for (const QByteArray &raw : files.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.isEmpty()) {
            section = None;
            continue;
        }
        if (line == "%FILES%") {
            section = Files;
        } else if (line == "%BACKUP%") {
            section = Backup;
        } else if (line.startsWith('%')) {
            section = None;
        } else if (section == Files && line.startsWith("etc/") && !line.endsWith('/')) {
            db.owned.insert(u'/' + QString::fromUtf8(line));
        } else if (section == Backup) {
            const qsizetype tab = line.indexOf('\t');
            if (tab > 0)
                db.conffiles.insert(u'/' + QString::fromUtf8(line.left(tab)), Conffile{package, line.mid(tab + 1).trimmed().toLower(), 1});
        }
    }
}

void PackageDb::parseRpmQuery(const QByteArray &output, Db &db)
{
    constexpr int RPMFILE_CONFIG = 1;
    for (const QByteArray &line : output.split('\n')) {
        const QList<QByteArray> f = line.split('\t');
        if (f.size() < 5)
            continue;
        const QString path = QString::fromUtf8(f.at(4));
        if (underEtc(path))
            db.owned.insert(path);
        // Folders and ghost files have no digest.
        if ((f.at(1).toInt() & RPMFILE_CONFIG) && !f.at(3).isEmpty())
            db.conffiles.insert(path, Conffile{QString::fromUtf8(f.at(0)), f.at(3).toLower(), f.at(2).toInt() > 0 ? f.at(2).toInt() : 1});
    }
}

PackageDb::Db PackageDb::load(const QString &root)
{
    Db db;
    const QString r = root.endsWith(u'/') ? root.chopped(1) : root;
    if (QFileInfo::exists(r + QStringLiteral("/var/lib/dpkg/status"))) {
        db.kind = Kind::Dpkg;
        parseDpkgStatus(readAll(r + QStringLiteral("/var/lib/dpkg/status")), db);
        const QDir info(r + QStringLiteral("/var/lib/dpkg/info"));
        for (const QString &f : info.entryList({QStringLiteral("*.list")}, QDir::Files))
            parseDpkgList(readAll(info.filePath(f)), db);
        parseUcfHashfile(readAll(r + QStringLiteral("/var/lib/ucf/hashfile")), readAll(r + QStringLiteral("/var/lib/ucf/registry")), db);
        return db;
    }
    const QDir pacman(r + QStringLiteral("/var/lib/pacman/local"));
    if (pacman.exists()) {
        db.kind = Kind::Pacman;
        for (const QString &pkg : pacman.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            // "<name>-<version>-<release>": the name is what desc says.
            QString name = pkg;
            const QByteArray desc = readAll(pacman.filePath(pkg + QStringLiteral("/desc")));
            const qsizetype at = desc.indexOf("%NAME%\n");
            if (at >= 0)
                name = QString::fromUtf8(desc.mid(at + 7).split('\n').value(0)).trimmed();
            parsePacmanFiles(name, readAll(pacman.filePath(pkg + QStringLiteral("/files"))), db);
        }
        return db;
    }
    const QString rpm = QStandardPaths::findExecutable(QStringLiteral("rpm"));
    if (!rpm.isEmpty() && root == QLatin1String("/")
        && (QFileInfo::exists(QStringLiteral("/var/lib/rpm")) || QFileInfo::exists(QStringLiteral("/usr/lib/sysimage/rpm")))) {
        QProcess p;
        p.start(rpm, {QStringLiteral("-qa"), QStringLiteral("--qf"),
                      QStringLiteral("[%{=NAME}\\t%{FILEFLAGS}\\t%{=FILEDIGESTALGO}\\t%{FILEDIGESTS}\\t%{FILENAMES}\\n]")});
        if (p.waitForFinished(120000) && p.exitCode() == 0) {
            db.kind = Kind::Rpm;
            parseRpmQuery(p.readAllStandardOutput(), db);
        }
    }
    return db;
}

PackageDb::State PackageDb::stateOf(const Db &db, const QString &path, QString *package)
{
    if (!db.available())
        return State::Unknown;
    const auto it = db.conffiles.constFind(path);
    if (it != db.conffiles.constEnd()) {
        if (package)
            *package = it->package;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return State::Unknown; // cannot tell without reading it
        QCryptographicHash hash(hashFor(it->algorithm));
        hash.addData(&f);
        return hash.result().toHex() == it->digest ? State::Unchanged : State::Changed;
    }
    if (!underEtc(path))
        return State::Unknown;
    return db.owned.contains(path) ? State::PackageFile : State::Local;
}

bool PackageDb::isGenerated(const Db &db, const QString &path)
{
    const auto it = db.conffiles.constFind(path);
    return it != db.conffiles.constEnd() && it->generated;
}

QString PackageDb::describe(State state, const QString &package, bool html, bool generated)
{
    const QString p = html ? QStringLiteral("<b>%1</b>").arg(package.toHtmlEscaped()) : package;
    // "Configuration of openssh-client, as installed" / "Set up by
    // grub-efi-amd64 at installation, changed since"
    const QString what = generated ? QStringLiteral("Set up by %1 at installation").arg(p) : QStringLiteral("Configuration of %1").arg(p);
    switch (state) {
    case State::Unchanged:
        return generated ? QStringLiteral("%1, unchanged").arg(what) : QStringLiteral("%1, as installed").arg(what);
    case State::Changed:
        return QStringLiteral("%1, %2 since").arg(what, html ? QStringLiteral("<b>changed</b>") : QStringLiteral("changed"));
    case State::Local:
        return QStringLiteral("Made on this machine: no package owns it");
    case State::PackageFile:
        return QStringLiteral("A file of a package, not declared as configuration: an update may replace it");
    case State::Unknown:
        break;
    }
    return QString();
}
