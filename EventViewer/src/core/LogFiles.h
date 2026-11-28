#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

//
// The classic text logs under /var/log that predate (or live beside) the
// journal: Xorg.0.log, dpkg.log, apt/history.log, boot.log, cups/error_log...
// Binary ones (wtmp, btmp, lastlog), compressed rotations (.gz, .xz, .zst) and
// the journal's own directory are left out. A file this user cannot read is
// still listed, so it is clear it exists and that root can open it.
//
namespace LogFiles {

struct File
{
    QString path;      // "/var/log/apt/history.log"
    QString name;      // "apt/history.log", relative to the log directory
    qint64 size = 0;
    QDateTime modified;
    bool readable = false;
};

QList<File> list(const QString &root = QStringLiteral("/var/log"));

/// The file's text, at most \a maxBytes of its END (logs grow at the end);
/// \a truncated says whether the beginning was cut off.
QString readTail(const QString &path, qint64 maxBytes, bool *truncated, QString *error);

} // namespace LogFiles
