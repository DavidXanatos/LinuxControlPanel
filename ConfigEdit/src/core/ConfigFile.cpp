#include "core/ConfigFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTemporaryFile>
#include <QXmlStreamReader>

#include <sys/stat.h>
#include <unistd.h>

namespace {

QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name), {QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin"),
                                                                QStringLiteral("/sbin"), QStringLiteral("/bin")});
}

struct Run
{
    int code = -1;
    QString output;
};

Run run(const QString &exe, const QStringList &args)
{
    Run r;
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(exe, args);
    if (!p.waitForStarted(5000) || !p.waitForFinished(20000)) {
        p.kill();
        r.output = QStringLiteral("did not run");
        return r;
    }
    r.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    r.output = QString::fromLocal8Bit(p.readAll()).trimmed();
    return r;
}

QByteArray encode(const QString &text, const ConfigFile::Loaded &like)
{
    QString t = text;
    if (like.crlf)
        t.replace(u'\n', QStringLiteral("\r\n"));
    QByteArray out = like.utf8 ? t.toUtf8() : t.toLatin1();
    if (like.utf8 && like.bom)
        out.prepend("\xEF\xBB\xBF");
    return out;
}

/// \a text in a private temporary file, for a checker that wants a path.
bool tempCopy(QTemporaryFile &tmp, const QString &text, QFileDevice::Permissions perms = {})
{
    if (!tmp.open())
        return false;
    tmp.write(text.toUtf8());
    tmp.flush();
    if (perms)
        tmp.setPermissions(perms);
    return true;
}

} // namespace

ConfigFile::Loaded ConfigFile::load(const QString &path)
{
    Loaded l;
    const QFileInfo fi(path);
    if (fi.isSymLink())
        l.target = fi.canonicalFilePath();
    const QString real = l.target.isEmpty() ? path : l.target;
    QFile f(real);
    if (!f.open(QIODevice::ReadOnly)) {
        l.error = f.errorString();
        return l;
    }
    if (f.size() > 16 * 1024 * 1024) {
        l.error = QStringLiteral("The file is larger than 16 MB.");
        return l;
    }
    QByteArray data = f.readAll();
    l.size = data.size();
    l.modified = QFileInfo(real).lastModified();
    if (data.left(8192).contains('\0')) {
        l.binary = true;
        l.error = QStringLiteral("This is a binary file, not a text file.");
        return l;
    }
    if (data.startsWith("\xEF\xBB\xBF")) {
        l.bom = true;
        data.remove(0, 3);
    }
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    l.text = utf8.decode(data);
    if (utf8.hasError()) {
        l.utf8 = false;
        l.text = QString::fromLatin1(data);
    }
    l.crlf = l.text.contains(QLatin1String("\r\n"));
    if (l.crlf)
        l.text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    l.writable = ::access(QFile::encodeName(real).constData(), W_OK) == 0;
    l.ok = true;
    return l;
}

ConfigFile::Check ConfigFile::validate(const QString &path, const QString &text)
{
    Check c;
    const QString real = QFileInfo(path).isSymLink() ? QFileInfo(path).canonicalFilePath() : path;
    const QString name = QFileInfo(real).fileName();
    const QString dir = QFileInfo(real).absolutePath();

    if (real == QLatin1String("/etc/sudoers") || dir == QLatin1String("/etc/sudoers.d")) {
        c.what = QStringLiteral("visudo");
        const QString visudo = tool("visudo");
        if (visudo.isEmpty())
            return c;
        QTemporaryFile tmp;
        if (!tempCopy(tmp, text, QFileDevice::ReadOwner | QFileDevice::ReadGroup))
            return c;
        Run r = run(visudo, {QStringLiteral("-c"), QStringLiteral("-f"), tmp.fileName()});
        if (r.code != 0) {
            c.verdict = Check::Verdict::Refuse;
            c.message = r.output.replace(tmp.fileName(), name);
            if (c.message.isEmpty())
                c.message = QStringLiteral("visudo found an error.");
        }
        return c;
    }
    if (name.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        c.what = QStringLiteral("JSON");
        QJsonParseError err;
        QJsonDocument::fromJson(text.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError && !text.trimmed().isEmpty()) {
            const int line = text.left(err.offset).count(u'\n') + 1;
            c.verdict = Check::Verdict::Warn;
            c.message = QStringLiteral("Line %1: %2").arg(line).arg(err.errorString());
        }
        return c;
    }
    static const QStringList xmlExt{QStringLiteral(".xml"), QStringLiteral(".xbel"), QStringLiteral(".plist"),
                                    QStringLiteral(".policy")};
    for (const QString &e : xmlExt) {
        if (name.endsWith(e, Qt::CaseInsensitive)) {
            c.what = QStringLiteral("XML");
            QXmlStreamReader xml(text);
            while (!xml.atEnd())
                xml.readNext();
            if (xml.hasError()) {
                c.verdict = Check::Verdict::Warn;
                c.message = QStringLiteral("Line %1: %2").arg(xml.lineNumber()).arg(xml.errorString());
            }
            return c;
        }
    }
    if (real == QLatin1String("/etc/fstab")) {
        c.what = QStringLiteral("findmnt --verify");
        const QString findmnt = tool("findmnt");
        QTemporaryFile tmp;
        if (findmnt.isEmpty() || !tempCopy(tmp, text))
            return c;
        Run r = run(findmnt, {QStringLiteral("--verify"), QStringLiteral("--tab-file"), tmp.fileName()});
        if (r.code != 0) {
            c.verdict = Check::Verdict::Warn;
            c.message = r.output.replace(tmp.fileName(), name);
        }
        return c;
    }
    if (real == QLatin1String("/etc/ssh/sshd_config") || dir == QLatin1String("/etc/ssh/sshd_config.d")) {
        c.what = QStringLiteral("sshd -t");
        const QString sshd = tool("sshd");
        // sshd -t reads the host keys: only root can run it.
        if (sshd.isEmpty() || ::geteuid() != 0 || dir != QLatin1String("/etc/ssh"))
            return c;
        QTemporaryFile tmp;
        if (!tempCopy(tmp, text))
            return c;
        Run r = run(sshd, {QStringLiteral("-t"), QStringLiteral("-f"), tmp.fileName()});
        if (r.code != 0) {
            c.verdict = Check::Verdict::Warn;
            c.message = r.output.replace(tmp.fileName(), name);
        }
        return c;
    }
    return c;
}

bool ConfigFile::save(const QString &path, const QString &text, const Loaded &like, QString *error)
{
    // Through a symlink to what it points at: replacing the link with a file
    // would cut it off from the package or setup that made it.
    const QFileInfo fi(path);
    const QString real = fi.isSymLink() ? fi.canonicalFilePath() : path;
    if (real.isEmpty()) {
        *error = QStringLiteral("The link points nowhere.");
        return false;
    }
    struct stat before;
    const bool existed = ::stat(QFile::encodeName(real).constData(), &before) == 0;

    QSaveFile out(real);
    // A file one may write in a folder one may not (rare): write in place.
    out.setDirectWriteFallback(true);
    if (!out.open(QIODevice::WriteOnly)) {
        *error = out.errorString();
        return false;
    }
    out.write(encode(text, like));
    if (!out.commit()) {
        *error = out.errorString();
        return false;
    }
    if (existed) {
        // The new file is ours: give back the mode, and as root the owner
        // (a user's file edited as root stays the user's).
        ::chmod(QFile::encodeName(real).constData(), before.st_mode & 07777);
        if (::geteuid() == 0) {
            if (::chown(QFile::encodeName(real).constData(), before.st_uid, before.st_gid) != 0) {
                *error = QStringLiteral("Saved, but the owner could not be restored.");
                return false;
            }
        }
    }
    return true;
}

bool ConfigFile::create(const QString &path, QString *error)
{
    QFile f(path);
    if (f.exists()) {
        *error = QStringLiteral("It exists already.");
        return false;
    }
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        *error = f.errorString();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    // As root in someone's home: theirs, like the folder.
    if (::geteuid() == 0) {
        struct stat parent;
        if (::stat(QFile::encodeName(QFileInfo(path).absolutePath()).constData(), &parent) == 0 && parent.st_uid != 0)
            if (::chown(QFile::encodeName(path).constData(), parent.st_uid, parent.st_gid) != 0)
                *error = QStringLiteral("Created, but not given to the folder's owner.");
    }
    return true;
}
