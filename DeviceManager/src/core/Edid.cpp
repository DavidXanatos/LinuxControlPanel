#include "core/Edid.h"

#include "core/HwIds.h"

#include <QtMath>

namespace {

const char kEdidHeader[8] = {0x00, '\xff', '\xff', '\xff', '\xff', '\xff', '\xff', 0x00};

inline quint8 b(const QByteArray &d, int i)
{
    return static_cast<quint8>(d.at(i));
}

// Manufacturer ID is three 5-bit letters packed big-endian into two bytes.
QString decodeManufacturer(quint8 hi, quint8 lo)
{
    const quint16 packed = static_cast<quint16>((hi << 8) | lo);
    QString out;
    for (int shift : {10, 5, 0}) {
        const int letter = (packed >> shift) & 0x1f;
        if (letter < 1 || letter > 26)
            return {};
        out.append(QChar(QLatin1Char('A' + letter - 1)));
    }
    return out;
}

// 18-byte descriptor text fields are space padded and terminated by 0x0a.
QString descriptorText(const QByteArray &d, int off)
{
    QByteArray raw = d.mid(off + 5, 13);
    const int nl = raw.indexOf('\n');
    if (nl >= 0)
        raw.truncate(nl);
    return QString::fromLatin1(raw).trimmed();
}

struct Timing {
    int width = 0;
    int height = 0;
    double refresh = 0.0;
    double clockMHz = 0.0;
};

Timing decodeDetailedTiming(const QByteArray &d, int off)
{
    Timing t;
    const int pixClock = (b(d, off + 1) << 8) | b(d, off);
    if (pixClock == 0)
        return t;

    t.clockMHz = pixClock / 100.0;
    const int hActive = b(d, off + 2) | ((b(d, off + 4) & 0xf0) << 4);
    const int hBlank = b(d, off + 3) | ((b(d, off + 4) & 0x0f) << 8);
    const int vActive = b(d, off + 5) | ((b(d, off + 7) & 0xf0) << 4);
    const int vBlank = b(d, off + 6) | ((b(d, off + 7) & 0x0f) << 8);

    const int hTotal = hActive + hBlank;
    const int vTotal = vActive + vBlank;
    t.width = hActive;
    t.height = vActive;
    if (hTotal > 0 && vTotal > 0)
        t.refresh = (pixClock * 10000.0) / (double(hTotal) * double(vTotal));
    return t;
}

} // namespace

QString EdidInfo::displayName() const
{
    if (!valid)
        return QStringLiteral("Unknown monitor");

    // The descriptor name is used verbatim when present. Prepending the first
    // word of the pnp.ids vendor string produced nonsense like "Red QEMU
    // Monitor" from "Red Hat, Inc.", and the manufacturer is shown on its own
    // row anyway.
    QString name = monitorName;
    if (name.isEmpty()) {
        const QString vendor = manufacturerName.isEmpty() ? manufacturerId : manufacturerName;
        name = vendor.isEmpty()
                   ? QStringLiteral("Generic monitor")
                   : QStringLiteral("%1 monitor").arg(vendor);
    }

    if (preferredWidth > 0 && preferredHeight > 0) {
        name += QStringLiteral(" (%1×%2").arg(preferredWidth).arg(preferredHeight);
        if (diagonalInches >= 1.0)
            name += QStringLiteral(", %1\"").arg(diagonalInches, 0, 'f', 1);
        name += QLatin1Char(')');
    }
    return name;
}

EdidInfo parseEdid(const QByteArray &blob)
{
    EdidInfo info;
    if (blob.size() < 128)
        return info;
    if (blob.left(8) != QByteArray(kEdidHeader, 8))
        return info;

    info.valid = true;

    quint8 sum = 0;
    for (int i = 0; i < 128; ++i)
        sum = static_cast<quint8>(sum + b(blob, i));
    info.checksumOk = (sum == 0);

    info.manufacturerId = decodeManufacturer(b(blob, 8), b(blob, 9));
    if (!info.manufacturerId.isEmpty())
        info.manufacturerName = HwIds::instance().pnpVendor(info.manufacturerId);

    info.productCode = static_cast<quint16>(b(blob, 10) | (b(blob, 11) << 8));
    info.serialNumber = static_cast<quint32>(b(blob, 12) | (b(blob, 13) << 8)
                                             | (b(blob, 14) << 16) | (b(blob, 15) << 24));
    info.manufactureWeek = b(blob, 16);
    info.manufactureYear = 1990 + b(blob, 17);
    info.edidVersion = QStringLiteral("%1.%2").arg(b(blob, 18)).arg(b(blob, 19));
    info.digitalInput = (b(blob, 20) & 0x80) != 0;
    info.widthMm = b(blob, 21) * 10;
    info.heightMm = b(blob, 22) * 10;
    if (info.widthMm > 0 && info.heightMm > 0) {
        info.diagonalInches =
            std::sqrt(double(info.widthMm) * info.widthMm + double(info.heightMm) * info.heightMm)
            / 25.4;
    }
    if (b(blob, 23) != 0xff)
        info.gamma = 1.0 + b(blob, 23) / 100.0;

    const quint8 features = b(blob, 24);
    if (features & 0x80) info.featureFlags << QStringLiteral("Standby supported");
    if (features & 0x40) info.featureFlags << QStringLiteral("Suspend supported");
    if (features & 0x20) info.featureFlags << QStringLiteral("Active off / very low power");
    if (features & 0x04) info.featureFlags << QStringLiteral("sRGB default colour space");
    if (features & 0x02) info.featureFlags << QStringLiteral("Preferred timing mode");
    if (features & 0x01) info.featureFlags << QStringLiteral("Continuous frequency");

    // Established timings (bytes 35-37) - only the common ones are worth listing.
    struct EstTiming { int byteIndex; quint8 mask; const char *text; };
    static const EstTiming kEstablished[] = {
        {35, 0x80, "720x400 @ 70 Hz"},  {35, 0x40, "720x400 @ 88 Hz"},
        {35, 0x20, "640x480 @ 60 Hz"},  {35, 0x10, "640x480 @ 67 Hz"},
        {35, 0x08, "640x480 @ 72 Hz"},  {35, 0x04, "640x480 @ 75 Hz"},
        {35, 0x02, "800x600 @ 56 Hz"},  {35, 0x01, "800x600 @ 60 Hz"},
        {36, 0x80, "800x600 @ 72 Hz"},  {36, 0x40, "800x600 @ 75 Hz"},
        {36, 0x20, "832x624 @ 75 Hz"},  {36, 0x10, "1024x768 @ 87 Hz (interlaced)"},
        {36, 0x08, "1024x768 @ 60 Hz"}, {36, 0x04, "1024x768 @ 70 Hz"},
        {36, 0x02, "1024x768 @ 75 Hz"}, {36, 0x01, "1280x1024 @ 75 Hz"},
        {37, 0x80, "1152x870 @ 75 Hz"},
    };
    for (const EstTiming &e : kEstablished) {
        if (b(blob, e.byteIndex) & e.mask)
            info.standardModes << QLatin1String(e.text);
    }

    // Standard timing identifiers (bytes 38-53), 8 x 2 bytes.
    for (int i = 38; i <= 52; i += 2) {
        const quint8 hByte = b(blob, i);
        const quint8 vByte = b(blob, i + 1);
        if (hByte <= 0x01)
            continue;
        const int width = (hByte + 31) * 8;
        int height = width;
        switch ((vByte >> 6) & 0x03) {
        case 0: height = width * 10 / 16; break; // 16:10
        case 1: height = width * 3 / 4;   break; // 4:3
        case 2: height = width * 4 / 5;   break; // 5:4
        case 3: height = width * 9 / 16;  break; // 16:9
        }
        const int refresh = (vByte & 0x3f) + 60;
        info.standardModes << QStringLiteral("%1x%2 @ %3 Hz").arg(width).arg(height).arg(refresh);
    }

    // Four 18-byte descriptors starting at byte 54.
    bool havePreferred = false;
    for (int d = 0; d < 4; ++d) {
        const int off = 54 + d * 18;
        if (off + 18 > blob.size())
            break;

        const bool isTiming = (b(blob, off) != 0 || b(blob, off + 1) != 0);
        if (isTiming) {
            const Timing t = decodeDetailedTiming(blob, off);
            if (t.width > 0 && !havePreferred) {
                info.preferredWidth = t.width;
                info.preferredHeight = t.height;
                info.preferredRefreshHz = t.refresh;
                info.pixelClockMHz = t.clockMHz;
                havePreferred = true;
            } else if (t.width > 0) {
                info.standardModes << QStringLiteral("%1x%2 @ %3 Hz (detailed)")
                                          .arg(t.width)
                                          .arg(t.height)
                                          .arg(t.refresh, 0, 'f', 1);
            }
            continue;
        }

        switch (b(blob, off + 3)) {
        case 0xfc: {
            const QString text = descriptorText(blob, off);
            // A long name can be split across two 0xFC descriptors.
            info.monitorName = info.monitorName.isEmpty()
                                   ? text
                                   : info.monitorName + QLatin1Char(' ') + text;
            break;
        }
        case 0xff:
            info.serialText = descriptorText(blob, off);
            break;
        case 0xfe: {
            const QString text = descriptorText(blob, off);
            if (!text.isEmpty())
                info.textDescriptors << text;
            break;
        }
        case 0xfd:
            info.textDescriptors << QStringLiteral("Range limits: %1-%2 Hz vertical, %3-%4 kHz "
                                                   "horizontal")
                                        .arg(b(blob, off + 5))
                                        .arg(b(blob, off + 6))
                                        .arg(b(blob, off + 7))
                                        .arg(b(blob, off + 8));
            break;
        default:
            break;
        }
    }

    info.monitorName = info.monitorName.trimmed();
    info.extensionBlocks = b(blob, 126);
    info.standardModes.removeDuplicates();
    return info;
}
