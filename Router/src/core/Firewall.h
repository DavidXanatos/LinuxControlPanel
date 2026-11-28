#pragma once

#include "core/Nft.h"
#include "core/Rule.h"

#include <QList>
#include <QString>

//
// LinuxCP's own firewall: the nftables table "inet linuxcp", which new
// rules go to. Its rules, address lists and defaults are kept in
// /etc/linuxcp/router/firewall.json and loaded as one script, atomically
// (the table is replaced whole). The script is also saved to
// /etc/linuxcp/router/firewall.nft, which linuxcp-firewall.service loads at
// boot -- after nftables.service, so no distribution file is changed.
//
// Other tables are edited in place (Nft::replaceRule, ...); those taken
// over ("adopted") are saved into the same file, so they come back at boot
// as they were left.
//
namespace Firewall {

struct OwnRule
{
    Nft::Section section = Nft::Section::Filter;
    Rule rule;
};

struct ListEntry
{
    QString address;
    QString timeout;
    QString comment;
};

struct AddressList
{
    QString name;
    QString family = QStringLiteral("ipv4"); // ipv4, ipv6
    QList<ListEntry> entries;
    bool timeouts = false;  // entries may expire (dynamic lists)
};

struct Config
{
    bool enabled = false;       // the table is loaded (and at boot)
    // Windows' "Inbound connections": allow, or block what no rule allows.
    bool blockIncoming = false;
    bool blockForward = false;
    bool blockOutgoing = false;
    bool allowPing = true;      // with blocking: ICMP echo still answered
    QList<OwnRule> rules;
    QList<AddressList> lists;
    QList<QPair<QString, QString>> adopted; // family, table

    QList<OwnRule> rulesOf(Nft::Section s) const;
    const AddressList *list(const QString &name) const;
};

/// The base chains of each section, in WinBox's names.
QStringList chainsOf(Nft::Section s);
/// The nft chain a rule of \a s in \a chain lives in ("mangle_prerouting").
QString nftChain(Nft::Section s, const QString &chain);
QString sectionKey(Nft::Section s);
Nft::Section sectionFromKey(const QString &key);

QString configFile();
QString scriptFile();
QString unitName();

Config load();
bool save(const Config &c, QString *error);

/// The table as an nft script that replaces it whole.
QString script(const Config &c);
/// Comments marking the rules the defaults add (not the user's).
bool isAutoRule(const Rule &r);

/// Checks, then loads \a c into the kernel (or removes the table when it is
/// not enabled). With \a persist also saves it and sets up the boot service.
bool apply(const Config &c, bool persist, QString *error);
/// Saves the config, the boot script (with the adopted tables' current
/// state) and the service.
bool persist(const Config &c, QString *error);

/// Live counters for LinuxCP's rules from the ruleset: per section and
/// chain, in the rules' order (disabled and automatic rules have none).
void takeCounters(Config &c, const Nft::Ruleset &rs);

/// Whether the boot service is set up.
bool bootEnabled();

} // namespace Firewall
