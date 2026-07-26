#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

// Thin, defensive helpers for reading sysfs. Every function is total: on any
// error it returns an empty/default value rather than throwing, because sysfs
// attributes routinely disappear or EIO while being enumerated.
namespace Sysfs {

// Trimmed text contents of a file, or an empty string.
QString read(const QString &path);
QString read(const QString &dir, const QString &attr);

// Raw contents, capped at maxBytes.
QByteArray readRaw(const QString &path, qint64 maxBytes = 1 << 20);

// Parses "0x1234" / "1234" style attributes. ok is set to false when missing.
qulonglong readNumber(const QString &dir, const QString &attr, bool *ok = nullptr);

bool exists(const QString &path);

// Canonical target of a symlink (empty if not a link), and just its basename.
QString linkTarget(const QString &path);
QString linkName(const QString &path);

// Sub-directory names, excluding "." / "..". Symlinks are excluded unless
// includeLinks is set.
QStringList subdirs(const QString &dir, bool includeLinks = false);

// True when dir looks like a kernel device node, i.e. it carries a uevent file.
bool isDeviceDir(const QString &dir);

// Reads every scalar attribute in dir. Skips binary blobs, write-only files and
// a blacklist of attributes that are expensive or unsafe to touch.
QMap<QString, QString> readAttributes(const QString &dir);

// True when the attribute is one readAttributes() deliberately skips.
bool isSkippedAttribute(const QString &name);

// Renders a byte count as "931.5 GB (1,000,204,886,016 bytes)".
QString formatBytes(qulonglong bytes);

// Just the scaled part, e.g. "931.5 GB". For use inside text that already
// supplies its own parentheses.
QString formatBytesShort(qulonglong bytes);

// Renders a block device's "size" attribute. The kernel always reports that in
// 512-byte units, independent of the device's logical_block_size, so callers
// must not scale it by logical_block_size.
QString formatSectors(qulonglong sectors512);

// Inserts thousands separators.
QString groupDigits(qulonglong value);

} // namespace Sysfs
