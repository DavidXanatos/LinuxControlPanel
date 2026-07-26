#pragma once

#include <QHash>
#include <QString>

// Lookup tables built from the hwdata files shipped by the distribution
// (pci.ids, usb.ids, pnp.ids). This is the same data lspci/lsusb use, read
// directly so we do not have to scrape their output for names.
//
// Loading is lazy and thread-safe: the first lookup parses the files once.
class HwIds
{
public:
    static HwIds &instance();

    // --- PCI ------------------------------------------------------------
    QString pciVendor(quint16 vendor) const;
    QString pciDevice(quint16 vendor, quint16 device) const;
    QString pciSubsystem(quint16 vendor, quint16 device, quint16 subVendor,
                         quint16 subDevice) const;
    // classCode is the 24-bit value from sysfs "class" (0xCCSSPP).
    QString pciClass(quint32 classCode) const;
    QString pciBaseClass(quint8 baseClass) const;
    QString pciSubClass(quint8 baseClass, quint8 subClass) const;

    // --- USB ------------------------------------------------------------
    QString usbVendor(quint16 vendor) const;
    QString usbProduct(quint16 vendor, quint16 product) const;
    QString usbClass(quint8 cls) const;
    QString usbSubClass(quint8 cls, quint8 sub) const;
    QString usbProtocol(quint8 cls, quint8 sub, quint8 proto) const;
    // Human readable "Class 0x03 (Human Interface Device), Subclass ..., Protocol ..."
    QString usbInterfaceDescription(quint8 cls, quint8 sub, quint8 proto) const;

    // --- PNP / ACPI -----------------------------------------------------
    // Accepts "PNP0303", "ACPI0003", "LEN0068" and returns the vendor name for
    // the 3-letter prefix when known.
    QString pnpVendor(const QString &pnpId) const;

    // Where the data actually came from, for the About box.
    QStringList sourceFiles() const;
    bool loaded() const;

private:
    HwIds() = default;
    void ensureLoaded() const;
    void loadPciIds(const QString &path);
    void loadUsbIds(const QString &path);
    void loadPnpIds(const QString &path);

    mutable bool m_loaded = false;
    mutable QStringList m_sources;

    QHash<quint16, QString> m_pciVendors;
    QHash<quint32, QString> m_pciDevices;    // vendor<<16 | device
    QHash<quint64, QString> m_pciSubsystems; // (vendor,device,subv,subd)
    QHash<quint32, QString> m_pciClasses;    // 0x01 | 0x0106 | 0x010601 style keys

    QHash<quint16, QString> m_usbVendors;
    QHash<quint32, QString> m_usbProducts;
    QHash<quint32, QString> m_usbClasses;

    QHash<QString, QString> m_pnpVendors;
};
