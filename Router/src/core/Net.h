#pragma once

#include "core/Cmd.h"

#include <QList>
#include <QString>
#include <QStringList>

//
// What the kernel says about the network, from "ip -j" and "tc -j": the
// interfaces with their counters, addresses, routes, policy rules,
// neighbours (ARP/NDP) and queues -- and the live changes WinBox makes
// (addresses, routes, ARP entries, link up/down, MTU) for what
// NetworkManager does not manage.
//
namespace Net {

struct Link
{
    int index = 0;
    QString name;
    QString kind;      // "", vlan, bridge, bond, wireguard, dummy, veth, tun, ...
    QString linkType;  // ether, loopback, none, ...
    QString mac;
    int mtu = 0;
    bool up = false;   // administratively
    bool running = false; // carrier
    QString operstate;
    QString master;    // bridge/bond it is a port of
    QString parent;    // VLAN: the interface it is on
    int vlanId = 0;
    quint64 rxBytes = 0, txBytes = 0, rxPackets = 0, txPackets = 0, rxErrors = 0, txErrors = 0, rxDropped = 0, txDropped = 0;
    QString typeText() const;
};

struct Address
{
    QString interface;
    QString family;    // inet, inet6
    QString address;   // with /prefix
    QString scope;
    bool dynamic = false; // from DHCP/SLAAC
    QString label;
    qint64 validLifetime = -1;
};

struct Route
{
    QString family;
    QString destination;  // "default", "10.0.0.0/8"
    QString gateway;
    QString interface;
    QString protocol;  // kernel, boot, static, dhcp, ra
    QString scope;
    QString type;      // unicast, blackhole, unreachable, prohibit, local, broadcast
    QString table;     // main, local, 100
    QString source;    // prefsrc
    int metric = 0;
    bool active() const { return type != QLatin1String("unreachable"); }
};

struct PolicyRule
{
    QString family;
    int priority = 0;
    QString from, to, iif, oif, fwmark, table, action;
};

struct Neighbor
{
    QString address;
    QString mac;
    QString interface;
    QString state;     // REACHABLE, STALE, PERMANENT, FAILED, ...
    bool permanent() const { return state.contains(QLatin1String("PERMANENT")); }
};

struct Qdisc
{
    QString interface;
    QString kind;      // fq_codel, cake, tbf, htb, noqueue, ...
    QString handle;
    QString parent;    // "root" for the root
    QString rate;      // cake bandwidth / tbf rate, when set
    quint64 bytes = 0, packets = 0, drops = 0;
};

QList<Link> links();
QList<Address> addresses();
QList<Route> routes();
QList<PolicyRule> policyRules();
QList<Neighbor> neighbors();
QList<Qdisc> qdiscs();

// Forwarding and the like: sysctl keys, live and saved in
// /etc/sysctl.d/90-linuxcp-router.conf.
struct Setting
{
    QString key;       // net.ipv4.ip_forward
    QString title;
    QString description;
};
const QList<Setting> &settings();
QString sysctl(const QString &key);
/// Live; with \a persist also in the sysctl.d file.
Cmd::Result setSysctl(const QString &key, const QString &value, bool persist);
QString sysctlFile();

// Live changes.
Cmd::Result addAddress(const QString &iface, const QString &address);
Cmd::Result deleteAddress(const QString &iface, const QString &address);
Cmd::Result addRoute(const Route &r);
Cmd::Result deleteRoute(const Route &r);
Cmd::Result addNeighbor(const QString &iface, const QString &address, const QString &mac);
Cmd::Result deleteNeighbor(const QString &iface, const QString &address);
Cmd::Result setLinkUp(const QString &iface, bool up);
Cmd::Result setMtu(const QString &iface, int mtu);
/// The ip arguments that make \a r (or remove it).
QStringList routeArgs(const Route &r);

// Queues: a bandwidth limit per interface (the root qdisc), kept in
// /etc/linuxcp/router/queues.json and set again at boot by
// linuxcp-queues.service (NetworkManager knows no cake).
struct QueueLimit
{
    QString interface;
    QString kind = QStringLiteral("cake"); // cake, fq_codel, tbf
    QString bandwidth;                     // "50mbit", for cake and tbf
};
QList<QueueLimit> queueLimits();
QStringList tcArgs(const QueueLimit &q);
/// Saves them and the boot script/service.
bool saveQueueLimits(const QList<QueueLimit> &list, QString *error);
QString queuesFile();
QString queuesScript();

/// "1.5 MiB", "300 kbit/s".
QString bytes(quint64 n);
QString rate(double bitsPerSecond);

} // namespace Net
