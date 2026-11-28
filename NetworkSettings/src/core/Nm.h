#pragma once

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

//
// NetworkManager through nmcli, the tool every NetworkManager system has --
// no libnm or D-Bus code of our own. Reading is synchronous (for a worker
// thread); changes are synchronous too and may take a moment while NM
// reconfigures, so the window runs them off the GUI thread as well.
//
// nmcli's terse output escapes ':' and '\' inside values; splitTerse()
// undoes that.
//
namespace Nm {

struct Device
{
    QString name;            // "enp130s0f0"
    QString type;            // ethernet, wifi, loopback, bridge, ...
    QString state;           // connected, disconnected, unavailable, unmanaged, connecting (...)
    QString connection;      // active profile's name
    QString connectionUuid;
    QString vendor, product, driver, driverVersion, firmware;
    QString mac;
    int mtu = 0;
    bool carrier = false;    // a cable / link is there
    int speedMbps = -1;      // -1: unknown (no link)
    QStringList ip4, ip6;    // "10.70.10.94/16"
    QString gateway4, gateway6;
    QStringList dns4, dns6;
    QStringList domains;
    QMap<QString, QString> dhcp4; // option -> value
    bool defaultRoute = false;    // the IPv4 default route goes out here

    bool isConnected() const { return state.startsWith(QLatin1String("connected")); }
    bool isManaged() const { return state != QLatin1String("unmanaged"); }
    /// Windows' words: Connected, Network cable unplugged, Disconnected, Disabled, ...
    QString statusText() const;
};

struct Connection
{
    QString name, uuid, type, device;   // device: where it is active now
    bool autoconnect = true;
    bool active = false;
    QString boundTo;                    // connection.interface-name ("" = any)
    QDateTime lastUsed;
};

struct Snapshot
{
    QList<Device> devices;
    QList<Connection> connections;
    QString hostname;
    QStringList dnsInUse;    // what the resolver uses (resolv.conf)
    bool networkingEnabled = true;
    QString error;
};

bool available();
Snapshot read();

/// One profile's settings (nmcli connection show <uuid>), key -> value.
QMap<QString, QString> settings(const QString &uuid, QString *error);

struct Result
{
    bool ok = false;
    QString message;  // nmcli's, on failure
};

/// nmcli connection modify <uuid> key value ... (pairs in \a changes).
Result modify(const QString &uuid, const QList<QPair<QString, QString>> &changes);
/// Applies a modified active profile to its device without tearing it down.
Result reapply(const QString &device);
Result up(const QString &uuid);
Result down(const QString &uuid);
Result connectDevice(const QString &device);
Result disconnectDevice(const QString &device);
/// A new ethernet profile for \a device; \a uuid gets its id.
Result addEthernet(const QString &name, const QString &device, QString *uuid);
Result remove(const QString &uuid);
/// hostnamectl set-hostname (asks for authentication).
Result setHostname(const QString &name);

// Wi-Fi
struct AccessPoint
{
    bool inUse = false;
    QString ssid, bssid, security;
    int signal = 0;
    int channel = 0;
};
QList<AccessPoint> scan(const QString &device, bool rescan);
/// Connects to \a ssid; the password reaches nmcli in a private file
/// (passwd-file), never on its command line.
Result connectWifi(const QString &device, const QString &ssid, const QString &password);

/// What nmcli -t prints: fields separated by ':', with '\:' and '\\' escaped.
QStringList splitTerse(const QString &line);

/// The device's byte counters (/sys/class/net/<dev>/statistics).
struct Counters
{
    quint64 rxBytes = 0, txBytes = 0, rxPackets = 0, txPackets = 0;
};
Counters counters(const QString &device);

/// nmcli general permissions: "settings.modify.system" -> "yes" / "no" / "auth".
QMap<QString, QString> permissions();
Result setNetworking(bool on);

/// Step by step, as Windows' troubleshooter: managed, link, connection,
/// address, gateway (ping), DNS (the resolver), internet (NetworkManager's
/// connectivity check). Stops at the first step a later one depends on.
struct Check
{
    QString what;
    bool ok = false;
    QString detail;
};
QList<Check> diagnose(const Device &device);

} // namespace Nm
