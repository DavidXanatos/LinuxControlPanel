#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>

//
// A firewall rule as WinBox shows one -- chain, addresses, protocol and
// ports, interfaces, connection state, action -- read from and written as
// nftables rule text. What has no field of its own ("ip ttl 64", "tcp flags
// syn", ...) is kept as written in `extra`, so a rule survives a round trip.
//
// Negation is a leading "!" on a value ("!10.0.0.0/8", "!eth0"); lists of
// values are comma-separated ("80,443", "eth0,eth1").
//
struct Rule
{
    QString chain;
    bool disabled = false;   // LinuxCP's rules only: kept, not loaded

    QString family;          // "", "ipv4", "ipv6" (meta nfproto)
    QString srcAddress, dstAddress;
    QString srcList, dstList; // address lists (nft sets), without '@'
    QString protocol;        // tcp, udp, icmp, icmpv6, sctp, gre, ...; "tcp,udp"
    QString srcPort, dstPort; // "22", "80,443", "1000-2000"
    QString inInterface, outInterface;
    QString connectionState; // "established,related", "new", "invalid"
    QString limit;           // "10/second burst 5 packets"
    QString extra;           // other expressions, as nft writes them

    bool counter = true;
    bool log = false;
    QString logPrefix;
    QString action;          // accept drop reject jump goto return masquerade snat dnat redirect mark notrack, "" = continue
    QString actionArg;       // jump target, to-address ("10.0.0.5", "10.0.0.5:80"), mark, reject type
    QString toPorts;         // masquerade/redirect: "8080", "1024-65535"
    QString comment;

    // Live counters (not saved).
    quint64 packets = 0, bytes = 0;

    /// \a setFamily tells whether address list \a name holds ipv4 or ipv6
    /// addresses ("ipv4"/"ipv6"), for "ip saddr @x" vs "ip6 saddr @x".
    using SetFamily = std::function<QString(const QString &name)>;

    static Rule parse(const QString &text);
    /// The rule as nft text, for a table of \a tableFamily (inet, ip, ip6,
    /// bridge, ...).
    QString toText(const QString &tableFamily, const SetFamily &setFamily = {}) const;

    /// What the Action column shows: "accept", "dst-nat to 10.0.0.5:80", ...
    QString actionText() const;
    /// The matches in short, for a one-line summary.
    QString summary() const;

    QJsonObject toJson() const;
    static Rule fromJson(const QJsonObject &o);

    bool operator==(const Rule &o) const { return toJson() == o.toJson(); }
};

/// nft's quoting of a string: "…" with escapes.
QString nftQuote(const QString &s);
