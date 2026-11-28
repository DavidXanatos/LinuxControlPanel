#pragma once

#include "core/Cmd.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

//
// DHCP server and DNS server/cache, as WinBox's IP > DHCP Server and IP >
// DNS: one dnsmasq of LinuxCP's own (linuxcp-dnsmasq.service), apart from
// any dnsmasq NetworkManager starts for shared connections. Its settings are
// kept in /etc/linuxcp/router/dhcp-dns.json and written out as
// /etc/linuxcp/router/dnsmasq.conf, checked with "dnsmasq --test" before
// the service is restarted.
//
namespace Dnsmasq {

struct DhcpServer
{
    QString name;          // also dnsmasq's tag
    QString interface;
    QString rangeStart, rangeEnd;
    QString netmask;       // "" = from the interface's address
    QString leaseTime = QStringLiteral("12h");
    QString gateway;       // "" = this machine
    QStringList dnsServers; // "" = this machine
    QString domain;
    bool disabled = false;
};

struct StaticLease
{
    QString mac, address, hostname, server; // server: a DhcpServer's name or ""
    QString comment;
};

struct DnsEntry
{
    QString name;          // host.example.lan
    QString address;       // A/AAAA; or the target of a CNAME
    bool cname = false;
    QString comment;
};

struct Config
{
    bool enabled = false;  // the service is wanted at all
    // DNS
    bool dns = true;
    bool allowRemote = false;      // answer the networks, not only this machine
    QStringList upstream;          // "" = the system's (from /etc/resolv.conf)
    int cacheSize = 1000;
    QString localDomain;           // names of DHCP clients get it
    QList<DnsEntry> staticDns;
    // DHCP
    QList<DhcpServer> servers;
    QList<StaticLease> leases;
    bool authoritative = true;
    bool logDhcp = false;
};

struct Lease
{
    QDateTime expires;
    QString mac, address, hostname, clientId;
};

QString configFile();
QString confFile();
QString leaseFile();
QString unitName();

Config load();
bool save(const Config &c, QString *error);
QString conf(const Config &c);

/// Writes the files, checks the configuration, sets up and restarts (or
/// stops) the service.
bool apply(const Config &c, QString *error);
/// "active", "inactive", "failed", "" (not set up).
QString serviceState();
QList<Lease> leases();

} // namespace Dnsmasq
