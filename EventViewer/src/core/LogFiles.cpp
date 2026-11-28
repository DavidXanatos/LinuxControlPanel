#include "core/LogFiles.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace {

bool isCompressed(const QString &name)
{
    for (const char *ext : {".gz", ".xz", ".zst", ".bz2", ".lz4", ".zip"}) {
        if (name.endsWith(QLatin1String(ext)))
            return true;
    }
    return false;
}

bool isKnownBinary(const QString &name)
{
    for (const char *n : {"wtmp", "btmp", "lastlog", "faillog", "utmp"}) {
        if (name == QLatin1String(n) || name.startsWith(QLatin1String(n) + QLatin1Char('.')))
            return true;
    }
    return name.endsWith(QLatin1String(".db")) || name.endsWith(QLatin1String(".journal"));
}

// A NUL in the first few KiB: not a text log.
bool looksBinary(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false; // cannot tell; keep it, it may be text root can read
    return f.read(4096).contains('\0');
}

} // namespace

QList<LogFiles::File> LogFiles::list(const QString &root)
{
    QList<File> out;
    const QDir base(root);
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString rel = base.relativeFilePath(path);
        // The journal keeps its own binary files; it is read through journalctl.
        if (rel.startsWith(QLatin1String("journal/")) || rel.count(u'/') > 2)
            continue;
        const QFileInfo fi = it.fileInfo();
        const QString name = fi.fileName();
        if (isCompressed(name) || isKnownBinary(name) || fi.size() == 0)
            continue;
        File f;
        f.path = path;
        f.name = rel;
        f.size = fi.size();
        f.modified = fi.lastModified();
        f.readable = fi.isReadable();
        if (f.readable && looksBinary(path))
            continue;
        out << f;
    }
    std::sort(out.begin(), out.end(), [](const File &a, const File &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return out;
}

QString LogFiles::readTail(const QString &path, qint64 maxBytes, bool *truncated, QString *error)
{
    *truncated = false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return QString();
    }
    const qint64 size = f.size();
    if (size > maxBytes) {
        f.seek(size - maxBytes);
        f.readLine(); // start at a whole line
        *truncated = true;
    }
    return QString::fromUtf8(f.readAll());
}
