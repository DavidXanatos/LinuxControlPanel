#pragma once

#include "core/Cmd.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

//
// NetworkManager as the place where interface, address, route and queue
// settings are kept, so they survive a reboot: its connection profiles,
// changed with nmcli and put into effect with "nmcli device reapply".
//
namespace NmCfg {

struct Connection
{
    QString name, uuid, type, device; // device: where it is active now
    QString interfaceName;   // connection.interface-name: the interface it is for
    bool active = false;
    QString master, slaveType;
    bool autoconnect = true;
    QString ipv4Method, ipv6Method;
    QStringList ipv4Addresses, ipv6Addresses;
    QString ipv4Gateway, ipv6Gateway;
    QStringList ipv4Routes, ipv6Routes;
    QStringList ipv4Dns, ipv6Dns;
    QString tcQdiscs;
    QString vlanParent;
    int vlanId = 0;
    /// The interface it is for: where it is active, else the one it names.
    QString iface() const { return device.isEmpty() ? interfaceName : device; }
};

struct Device
{
    QString name, type, state, connection;
    bool managed() const { return state != QLatin1String("unmanaged"); }
};

bool available();
QList<Connection> connections();
QList<Device> devices();
/// The profile that is (or would be) active on \a iface: the active one,
/// else one naming that interface.
const Connection *forInterface(const QList<Connection> &list, const QString &iface);

/// "nmcli connection modify <uuid> <prop> <value> ...".
Cmd::Result modify(const QString &uuid, const QStringList &propertyValues);
Cmd::Result reapply(const QString &device);
Cmd::Result up(const QString &uuid);
Cmd::Result down(const QString &uuid);
Cmd::Result remove(const QString &uuid);
Cmd::Result add(const QStringList &args);

// Interfaces WinBox makes, as profiles (nmcli connection add ...).
Cmd::Result addVlan(const QString &name, const QString &parent, int id);
Cmd::Result addBridge(const QString &name, bool stp);
Cmd::Result addBond(const QString &name, const QString &mode);
/// \a iface as a port of bridge or bond \a master (its own profile).
Cmd::Result addPort(const QString &master, const QString &masterType, const QString &iface);
Cmd::Result addDummy(const QString &name);
Cmd::Result addWireGuard(const QString &name, const QString &privateKey, int listenPort, const QString &address);

/// Adds or removes an address/route in \a c's profile ("+ipv4.addresses").
Cmd::Result changeList(const Connection &c, const QString &property, const QString &value, bool add);

/// The DHCPv4 lease on \a device: option -> value ("ip_address", "routers",
/// "dhcp_lease_time", "dhcp_server_identifier", "expiry").
QMap<QString, QString> dhcpLease(const QString &device);

} // namespace NmCfg
