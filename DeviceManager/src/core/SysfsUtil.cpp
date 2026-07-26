#include "core/SysfsUtil.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSet>

namespace Sysfs {
namespace {

// Attributes that are binary, enormous, write-only, or that trigger hardware
// side effects / long blocking reads. Never touched during enumeration.
const QSet<QString> &skipList()
{
    static const QSet<QString> s = {
        // binary blobs and mmap windows
        QStringLiteral("config"), QStringLiteral("rom"), QStringLiteral("vpd"),
        QStringLiteral("nvram"), QStringLiteral("eeprom"), QStringLiteral("descriptors"),
        QStringLiteral("bConfigurationValue"), QStringLiteral("port_bitmap"),
        // side-effecting / write-only
        QStringLiteral("remove"), QStringLiteral("rescan"), QStringLiteral("reset"),
        QStringLiteral("delete"), QStringLiteral("bind"), QStringLiteral("unbind"),
        QStringLiteral("enable"), QStringLiteral("driver_override"), QStringLiteral("trigger"),
        QStringLiteral("rescan_controller"), QStringLiteral("host_reset"),
        QStringLiteral("scan"), QStringLiteral("issue_lip"), QStringLiteral("reset_method"),
        QStringLiteral("authorized"), QStringLiteral("avoid_reset_quirk"),
        QStringLiteral("unload_heads"), QStringLiteral("uncorrectable_error_type"),
        // potentially slow or noisy
        QStringLiteral("smart_thresholds"), QStringLiteral("smart_data"),
        QStringLiteral("measure"), QStringLiteral("wakeup_count_show"),
    };
    return s;
}

bool looksBinary(const QByteArray &data)
{
    int inspect = static_cast<int>(qMin<qsizetype>(data.size(), 256));
    for (int i = 0; i < inspect; ++i) {
        const unsigned char c = static_cast<unsigned char>(data.at(i));
        if (c == 0)
            return true;
        // Allow tab/newline/CR plus printable + UTF-8 continuation bytes.
        if (c < 0x09 || (c > 0x0d && c < 0x20))
            return true;
    }
    return false;
}

} // namespace

QString read(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QByteArray data = f.read(1 << 16);
    if (looksBinary(data))
        return {};
    return QString::fromUtf8(data).trimmed();
}

QString read(const QString &dir, const QString &attr)
{
    return read(dir + QLatin1Char('/') + attr);
}

QByteArray readRaw(const QString &path, qint64 maxBytes)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.read(maxBytes);
}

qulonglong readNumber(const QString &dir, const QString &attr, bool *ok)
{
    const QString text = read(dir, attr);
    if (ok)
        *ok = false;
    if (text.isEmpty())
        return 0;

    bool parsed = false;
    qulonglong value = 0;
    if (text.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
        value = text.mid(2).toULongLong(&parsed, 16);
    else
        value = text.toULongLong(&parsed, 10);

    if (ok)
        *ok = parsed;
    return parsed ? value : 0;
}

bool exists(const QString &path)
{
    return QFileInfo::exists(path);
}

QString linkTarget(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.isSymLink())
        return {};
    return fi.canonicalFilePath();
}

QString linkName(const QString &path)
{
    const QString target = linkTarget(path);
    if (target.isEmpty())
        return {};
    return QFileInfo(target).fileName();
}

QStringList subdirs(const QString &dir, bool includeLinks)
{
    QDir d(dir);
    if (!d.exists())
        return {};

    QStringList out;
    const auto entries = d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    out.reserve(entries.size());
    for (const QFileInfo &fi : entries) {
        if (!includeLinks && fi.isSymLink())
            continue;
        out.append(fi.fileName());
    }
    return out;
}

bool isDeviceDir(const QString &dir)
{
    return QFileInfo::exists(dir + QLatin1String("/uevent"));
}

bool isSkippedAttribute(const QString &name)
{
    if (skipList().contains(name))
        return true;
    // resource0, resource1_wc, ... are mmap windows, not text.
    if (name.startsWith(QLatin1String("resource")) && name != QLatin1String("resource"))
        return true;
    return false;
}

QMap<QString, QString> readAttributes(const QString &dir)
{
    QMap<QString, QString> out;
    QDir d(dir);
    if (!d.exists())
        return out;

    const auto entries = d.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::System,
                                         QDir::Name);
    for (const QFileInfo &fi : entries) {
        const QString name = fi.fileName();
        if (isSkippedAttribute(name))
            continue;
        if (fi.isSymLink())
            continue;
        if (!fi.isReadable())
            continue;

        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray data = f.read(1 << 16);
        if (data.isEmpty() || looksBinary(data))
            continue;

        QString value = QString::fromUtf8(data).trimmed();
        if (value.isEmpty())
            continue;
        // Multi-line attributes (uevent, modes, ...) stay readable on one row.
        if (value.contains(QLatin1Char('\n')))
            value = value.split(QLatin1Char('\n'), Qt::SkipEmptyParts).join(QLatin1String(" | "));
        out.insert(name, value);
    }
    return out;
}

QString groupDigits(qulonglong value)
{
    return QLocale::system().toString(static_cast<qulonglong>(value));
}

namespace {
const char *const kUnits[] = {"bytes", "kB", "MB", "GB", "TB", "PB", "EB"};
} // namespace

QString formatBytesShort(qulonglong bytes)
{
    double v = static_cast<double>(bytes);
    int unit = 0;
    while (v >= 1000.0 && unit < 6) {
        v /= 1000.0;
        ++unit;
    }
    if (unit == 0)
        return QStringLiteral("%1 bytes").arg(groupDigits(bytes));
    return QStringLiteral("%1 %2").arg(v, 0, 'f', v < 10 ? 2 : 1).arg(QLatin1String(kUnits[unit]));
}

QString formatBytes(qulonglong bytes)
{
    if (bytes < 1000)
        return QStringLiteral("%1 bytes").arg(groupDigits(bytes));
    return QStringLiteral("%1 (%2 bytes)").arg(formatBytesShort(bytes), groupDigits(bytes));
}

QString formatSectors(qulonglong sectors512)
{
    return formatBytes(sectors512 * 512ull);
}

} // namespace Sysfs
