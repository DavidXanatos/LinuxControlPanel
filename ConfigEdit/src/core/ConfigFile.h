#pragma once

#include <QDateTime>
#include <QString>

//
// Reading and writing one configuration file without disturbing it:
//   - the encoding (UTF-8, with or without BOM, else Latin-1) and the line
//     endings (LF or CRLF) are kept as they were;
//   - a symlink is written through to its target, never replaced by a file;
//   - the file is replaced atomically (written beside it, then renamed), and
//     keeps its permissions and -- as root -- its owner and group;
//   - some files are checked before they are written: sudoers (visudo, a
//     broken one locks everyone out of sudo -- refused), JSON, XML, fstab
//     (findmnt --verify), sshd_config (sshd -t) -- warned.
//
namespace ConfigFile {

struct Loaded
{
    bool ok = false;
    QString error;
    QString text;          // with '\n' line ends
    bool utf8 = true;      // else Latin-1
    bool bom = false;
    bool crlf = false;
    bool binary = false;
    bool writable = false; // this process could write it (or its directory)
    QString target;        // the file a symlink points to ("" when not one)
    QDateTime modified;
    qint64 size = 0;
};

Loaded load(const QString &path);

struct Check
{
    enum class Verdict { Fine, Warn, Refuse };
    Verdict verdict = Verdict::Fine;
    QString what;          // "visudo", "JSON", ...
    QString message;
};

/// Checks \a text as the file at \a path would be, before it is written.
Check validate(const QString &path, const QString &text);

/// Writes \a text with \a like's encoding and line endings.
bool save(const QString &path, const QString &text, const Loaded &like, QString *error);

/// Creates an empty file (a new drop-in, say) with 0644.
bool create(const QString &path, QString *error);

} // namespace ConfigFile
