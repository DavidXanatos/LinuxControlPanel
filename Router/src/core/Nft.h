#pragma once

#include "core/Cmd.h"
#include "core/Rule.h"

#include <QList>
#include <QString>
#include <QStringList>

//
// The kernel's whole nftables ruleset -- every table, whoever made it
// (LinuxCP, nftables.conf, iptables-nft, NetworkManager, Docker, libvirt)
// -- and live changes to it by rule handle.
//
// Structure (tables, chains, sets and their elements) comes from
// "nft -j list ruleset"; each rule's text, handle and counters from
// "nft -a list ruleset", which is also what Rule::parse() reads.
//
namespace Nft {

/// WinBox's firewall tabs; where a chain's rules are shown.
enum class Section { Filter, Nat, Mangle, Raw };
QString sectionName(Section s);

struct Element
{
    QString value;    // "10.0.0.1", "10.0.0.0/8", "10.0.0.1-10.0.0.9"
    QString timeout;  // "1h", "" = none
    QString expires;  // what is left of it
    QString comment;
};

struct Set
{
    QString family, table, name;
    qint64 handle = 0;
    QString type;     // "ipv4_addr", "ipv6_addr", "inet_service", "ipv4_addr . inet_service"
    QStringList flags; // interval, timeout, constant, dynamic
    QString timeout;
    bool map = false;
    QList<Element> elements;
    /// "ipv4", "ipv6" or "" for what its addresses are.
    QString addressFamily() const;
};

struct RuleRef
{
    qint64 handle = 0;
    QString text;     // as nft lists it, without "# handle"
    Rule rule;        // parsed from text
};

struct Chain
{
    QString family, table, name;
    qint64 handle = 0;
    bool base = false;
    QString type;     // filter, nat, route
    QString hook;     // prerouting input forward output postrouting ingress egress
    int priority = 0;
    QString policy;   // accept, drop
    QList<RuleRef> rules;
    Section section = Section::Filter;
};

struct Table
{
    QString family, name;
    qint64 handle = 0;
    QList<Chain> chains;
    QList<Set> sets;
    bool ours() const { return family == QLatin1String("inet") && name == QLatin1String("linuxcp"); }
    /// Who probably made it: "LinuxCP", "iptables-nft", "NetworkManager", ...
    QString owner() const;
    const Set *set(const QString &name) const;
};

struct Ruleset
{
    QList<Table> tables;
    QString error;     // when nft could not be asked (not root, not installed)
    const Table *table(const QString &family, const QString &name) const;
};

Ruleset load();
/// "nft list ruleset", as text (for Safe Mode's snapshot).
QByteArray dump();
QByteArray dumpTable(const QString &family, const QString &name);

/// Runs an nft script atomically (all or nothing); \a check only checks.
Cmd::Result run(const QString &script, bool check = false);

QString quoteName(const QString &name);
/// "inet filter input" for commands.
QString chainSpec(const Chain &c);

// Live changes, by handle. Each returns nft's answer.
Cmd::Result replaceRule(const Chain &c, qint64 handle, const QString &text);
Cmd::Result deleteRule(const Chain &c, qint64 handle);
/// Before \a beforeHandle; 0 = at the end.
Cmd::Result insertRule(const Chain &c, const QString &text, qint64 beforeHandle = 0);
Cmd::Result setPolicy(const Chain &c, const QString &policy);
Cmd::Result resetCounters(const QString &family, const QString &table);
Cmd::Result deleteTable(const QString &family, const QString &table);
Cmd::Result addElement(const Set &s, const Element &e);
Cmd::Result deleteElement(const Set &s, const QString &value);
Cmd::Result addSet(const QString &family, const QString &table, const QString &name, const QString &type, bool interval, bool timeout);
Cmd::Result deleteSet(const Set &s);

/// iptables rules outside nftables (iptables-legacy), as iptables-save
/// writes them; "" when there are none or no such tool.
QString legacyIptables();

} // namespace Nft
