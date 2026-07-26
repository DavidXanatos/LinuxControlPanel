#pragma once

#include "core/DeviceInfo.h"

#include <QHash>
#include <QString>
#include <QVector>

// Walks /sys/devices and produces a fully described, categorised device set.
//
// sysfs is the same source lspci/lsusb/lsblk read, and unlike their text output
// it already encodes the real parent/child topology, which is what the
// "Devices by connection" view needs.
class DeviceScanner
{
public:
    struct Snapshot {
        QVector<DevicePtr> devices;                   // flat, in discovery order
        QHash<QString, DevicePtr> byPath;             // sysPath -> device
        QHash<QString, QVector<DevicePtr>> childrenOf; // parent sysPath -> children
        QVector<DevicePtr> roots;                     // devices with no device parent

        qint64 elapsedMs = 0;
        int visitedDirs = 0;

        DevicePtr find(const QString &sysPath) const { return byPath.value(sysPath); }
        QVector<DevicePtr> children(const QString &sysPath) const
        {
            return childrenOf.value(sysPath);
        }
    };

    // Root defaults to /sys/devices; overridable for testing.
    static Snapshot scan(const QString &devicesRoot = QStringLiteral("/sys/devices"));
};
