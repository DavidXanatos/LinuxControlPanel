#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Minimal EDID 1.x base-block decoder, enough to name a monitor and describe
// its preferred mode the way the Windows "Monitor" node does.
struct EdidInfo {
    bool valid = false;

    QString manufacturerId;   // three-letter PNP id, e.g. "DEL"
    QString manufacturerName; // resolved via pnp.ids when possible
    quint16 productCode = 0;
    quint32 serialNumber = 0;
    QString serialText;   // from the 0xFF descriptor, if present
    QString monitorName;  // from the 0xFC descriptor
    int manufactureWeek = 0;
    int manufactureYear = 0;
    QString edidVersion;
    bool digitalInput = false;
    int widthMm = 0;
    int heightMm = 0;
    double diagonalInches = 0.0;
    double gamma = 0.0;
    int extensionBlocks = 0;
    bool checksumOk = false;

    // Preferred detailed timing.
    int preferredWidth = 0;
    int preferredHeight = 0;
    double preferredRefreshHz = 0.0;
    double pixelClockMHz = 0.0;

    QStringList standardModes;  // "1920x1080 @ 60 Hz" style entries
    QStringList featureFlags;   // DPMS, sRGB, preferred-timing, ...
    QStringList textDescriptors;

    // A single line suitable for a tree caption.
    QString displayName() const;
};

// Decodes an EDID blob. Accepts the raw 128/256/... byte form found in
// /sys/class/drm/*/edid.
EdidInfo parseEdid(const QByteArray &blob);
