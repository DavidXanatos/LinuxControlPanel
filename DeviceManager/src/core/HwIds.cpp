#include "core/HwIds.h"

#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QStringList>

namespace {

QMutex g_loadMutex;

// hwdata lives in different places depending on the distro; take the first hit.
QString findDataFile(const QString &name)
{
    static const QStringList dirs = {
        QStringLiteral("/usr/share/hwdata"),
        QStringLiteral("/usr/share/misc"),
        QStringLiteral("/usr/share/hwids"),
        QStringLiteral("/var/lib/usbutils"),
        QStringLiteral("/usr/local/share/hwdata"),
    };
    for (const QString &dir : dirs) {
        const QString candidate = dir + QLatin1Char('/') + name;
        if (QFileInfo::exists(candidate))
            return candidate;
    }
    return {};
}

inline quint32 devKey(quint16 vendor, quint16 device)
{
    return (static_cast<quint32>(vendor) << 16) | device;
}

inline quint64 subKey(quint16 v, quint16 d, quint16 sv, quint16 sd)
{
    return (static_cast<quint64>(v) << 48) | (static_cast<quint64>(d) << 32)
         | (static_cast<quint64>(sv) << 16) | sd;
}

// Leading tab count tells us the nesting level in the .ids format.
int indentOf(const QByteArray &line)
{
    int n = 0;
    while (n < line.size() && line.at(n) == '\t')
        ++n;
    return n;
}

// Splits "1234  Some name" into its hex id and trailing name.
bool splitIdName(const QByteArray &body, QString *idText, QString *name)
{
    int sep = body.indexOf("  ");
    if (sep < 0) {
        // Some entries use a single tab as separator.
        sep = body.indexOf('\t');
        if (sep < 0)
            return false;
    }
    *idText = QString::fromLatin1(body.left(sep)).trimmed();
    *name = QString::fromUtf8(body.mid(sep)).trimmed();
    return !idText->isEmpty() && !name->isEmpty();
}

} // namespace

HwIds &HwIds::instance()
{
    static HwIds ids;
    return ids;
}

bool HwIds::loaded() const
{
    return m_loaded;
}

QStringList HwIds::sourceFiles() const
{
    ensureLoaded();
    return m_sources;
}

void HwIds::ensureLoaded() const
{
    if (m_loaded)
        return;

    QMutexLocker lock(&g_loadMutex);
    if (m_loaded)
        return;

    auto *self = const_cast<HwIds *>(this);
    const QString pci = findDataFile(QStringLiteral("pci.ids"));
    const QString usb = findDataFile(QStringLiteral("usb.ids"));
    const QString pnp = findDataFile(QStringLiteral("pnp.ids"));

    if (!pci.isEmpty()) {
        self->loadPciIds(pci);
        self->m_sources.append(pci);
    }
    if (!usb.isEmpty()) {
        self->loadUsbIds(usb);
        self->m_sources.append(usb);
    }
    if (!pnp.isEmpty()) {
        self->loadPnpIds(pnp);
        self->m_sources.append(pnp);
    }

    m_loaded = true;
}

void HwIds::loadPciIds(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;

    quint16 vendor = 0, device = 0;
    quint8 baseClass = 0, subClass = 0;
    bool inClasses = false;

    while (!f.atEnd()) {
        QByteArray line = f.readLine();
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const int indent = indentOf(line);
        const QByteArray body = line.mid(indent);

        // Class section: "C 03  Display controller"
        if (indent == 0 && body.startsWith("C ")) {
            inClasses = true;
            QString idText, name;
            if (splitIdName(body.mid(2), &idText, &name)) {
                baseClass = static_cast<quint8>(idText.toUInt(nullptr, 16));
                m_pciClasses.insert(baseClass, name);
            }
            continue;
        }

        // Other top-level sections in pci.ids are non-hex prefixed; ignore them.
        if (indent == 0 && body.size() > 1 && !isxdigit(static_cast<unsigned char>(body.at(0)))) {
            inClasses = false;
            continue;
        }

        QString idText, name;
        if (!splitIdName(body, &idText, &name))
            continue;

        if (inClasses) {
            if (indent == 1) {
                subClass = static_cast<quint8>(idText.toUInt(nullptr, 16));
                m_pciClasses.insert((static_cast<quint32>(baseClass) << 8) | subClass, name);
            } else if (indent == 2) {
                const quint8 progIf = static_cast<quint8>(idText.toUInt(nullptr, 16));
                m_pciClasses.insert((static_cast<quint32>(baseClass) << 16)
                                        | (static_cast<quint32>(subClass) << 8) | progIf,
                                    name);
            }
            continue;
        }

        if (indent == 0) {
            vendor = static_cast<quint16>(idText.toUInt(nullptr, 16));
            m_pciVendors.insert(vendor, name);
        } else if (indent == 1) {
            device = static_cast<quint16>(idText.toUInt(nullptr, 16));
            m_pciDevices.insert(devKey(vendor, device), name);
        } else if (indent == 2) {
            // "sv sd  name"
            const QStringList parts = idText.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() == 2) {
                const quint16 sv = static_cast<quint16>(parts.at(0).toUInt(nullptr, 16));
                const quint16 sd = static_cast<quint16>(parts.at(1).toUInt(nullptr, 16));
                m_pciSubsystems.insert(subKey(vendor, device, sv, sd), name);
            }
        }
    }
}

void HwIds::loadUsbIds(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;

    quint16 vendor = 0;
    quint8 cls = 0, sub = 0;
    // usb.ids has many trailing sections (AT, HID, R, BIAS, HUT, ...). Only the
    // vendor list and the device-class list interest us.
    enum Section { Vendors, Classes, Ignored } section = Vendors;

    while (!f.atEnd()) {
        QByteArray line = f.readLine();
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const int indent = indentOf(line);
        const QByteArray body = line.mid(indent);

        if (indent == 0) {
            if (body.startsWith("C ")) {
                section = Classes;
                QString idText, name;
                if (splitIdName(body.mid(2), &idText, &name)) {
                    cls = static_cast<quint8>(idText.toUInt(nullptr, 16));
                    m_usbClasses.insert(cls, name);
                }
                continue;
            }
            if (!isxdigit(static_cast<unsigned char>(body.at(0)))) {
                section = Ignored;
                continue;
            }
            section = Vendors;
        }

        if (section == Ignored)
            continue;

        QString idText, name;
        if (!splitIdName(body, &idText, &name))
            continue;

        if (section == Classes) {
            if (indent == 1) {
                sub = static_cast<quint8>(idText.toUInt(nullptr, 16));
                m_usbClasses.insert((static_cast<quint32>(cls) << 8) | sub, name);
            } else if (indent == 2) {
                const quint8 proto = static_cast<quint8>(idText.toUInt(nullptr, 16));
                m_usbClasses.insert((static_cast<quint32>(cls) << 16)
                                        | (static_cast<quint32>(sub) << 8) | proto,
                                    name);
            }
            continue;
        }

        if (indent == 0) {
            vendor = static_cast<quint16>(idText.toUInt(nullptr, 16));
            m_usbVendors.insert(vendor, name);
        } else if (indent == 1) {
            const quint16 product = static_cast<quint16>(idText.toUInt(nullptr, 16));
            m_usbProducts.insert(devKey(vendor, product), name);
        }
    }
}

void HwIds::loadPnpIds(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;

    while (!f.atEnd()) {
        QByteArray line = f.readLine();
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const int tab = line.indexOf('\t');
        if (tab <= 0)
            continue;
        const QString id = QString::fromLatin1(line.left(tab)).trimmed().toUpper();
        const QString name = QString::fromUtf8(line.mid(tab + 1)).trimmed();
        if (!id.isEmpty() && !name.isEmpty())
            m_pnpVendors.insert(id, name);
    }
}

// --- PCI ----------------------------------------------------------------

QString HwIds::pciVendor(quint16 vendor) const
{
    ensureLoaded();
    return m_pciVendors.value(vendor);
}

QString HwIds::pciDevice(quint16 vendor, quint16 device) const
{
    ensureLoaded();
    return m_pciDevices.value(devKey(vendor, device));
}

QString HwIds::pciSubsystem(quint16 vendor, quint16 device, quint16 subVendor,
                            quint16 subDevice) const
{
    ensureLoaded();
    return m_pciSubsystems.value(subKey(vendor, device, subVendor, subDevice));
}

QString HwIds::pciBaseClass(quint8 baseClass) const
{
    ensureLoaded();
    return m_pciClasses.value(baseClass);
}

QString HwIds::pciSubClass(quint8 baseClass, quint8 subClass) const
{
    ensureLoaded();
    return m_pciClasses.value((static_cast<quint32>(baseClass) << 8) | subClass);
}

QString HwIds::pciClass(quint32 classCode) const
{
    ensureLoaded();
    // Prefer the most specific description available: prog-if, then subclass,
    // then base class — exactly how lspci resolves it.
    if (const QString exact = m_pciClasses.value(classCode & 0xffffffu); !exact.isEmpty())
        return exact;
    if (const QString sub = m_pciClasses.value((classCode >> 8) & 0xffffu); !sub.isEmpty())
        return sub;
    return m_pciClasses.value((classCode >> 16) & 0xffu);
}

// --- USB ----------------------------------------------------------------

QString HwIds::usbVendor(quint16 vendor) const
{
    ensureLoaded();
    return m_usbVendors.value(vendor);
}

QString HwIds::usbProduct(quint16 vendor, quint16 product) const
{
    ensureLoaded();
    return m_usbProducts.value(devKey(vendor, product));
}

QString HwIds::usbClass(quint8 cls) const
{
    ensureLoaded();
    return m_usbClasses.value(cls);
}

QString HwIds::usbSubClass(quint8 cls, quint8 sub) const
{
    ensureLoaded();
    return m_usbClasses.value((static_cast<quint32>(cls) << 8) | sub);
}

QString HwIds::usbProtocol(quint8 cls, quint8 sub, quint8 proto) const
{
    ensureLoaded();
    return m_usbClasses.value((static_cast<quint32>(cls) << 16)
                              | (static_cast<quint32>(sub) << 8) | proto);
}

QString HwIds::usbInterfaceDescription(quint8 cls, quint8 sub, quint8 proto) const
{
    ensureLoaded();

    // Some usb.ids names are already parenthesised, e.g. class 0x00 is
    // "(Defined at Interface level)"; don't wrap those a second time.
    const auto annotate = [](const QString &label, quint8 value, const QString &name) {
        QString text = QStringLiteral("%1 0x%2").arg(label).arg(value, 2, 16, QLatin1Char('0'));
        if (name.isEmpty())
            return text;
        if (name.startsWith(QLatin1Char('(')))
            return text + QLatin1Char(' ') + name;
        return text + QStringLiteral(" (%1)").arg(name);
    };

    QStringList parts;
    parts << annotate(QStringLiteral("Class"), cls, usbClass(cls));
    // Subclass and protocol are only meaningful when the class is; omit the
    // noise for the common all-zero "see the interfaces" case.
    if (sub != 0 || proto != 0) {
        parts << annotate(QStringLiteral("subclass"), sub, usbSubClass(cls, sub));
        parts << annotate(QStringLiteral("protocol"), proto, usbProtocol(cls, sub, proto));
    }
    return parts.join(QStringLiteral(", "));
}

// --- PNP ----------------------------------------------------------------

QString HwIds::pnpVendor(const QString &pnpId) const
{
    ensureLoaded();
    if (pnpId.size() < 3)
        return {};
    // ACPI HIDs are <3 letters><4 hex digits>; the letters are the vendor.
    return m_pnpVendors.value(pnpId.left(3).toUpper());
}
