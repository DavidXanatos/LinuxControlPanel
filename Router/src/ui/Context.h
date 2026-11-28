#pragma once

#include "core/Dnsmasq.h"
#include "core/Firewall.h"
#include "core/Net.h"
#include "core/Nft.h"
#include "core/NmCfg.h"

#include <QObject>

#include <functional>

class QWidget;

//
// What the pages share: the state as last read (the firewall's own config,
// the whole nftables ruleset, DHCP/DNS, NetworkManager's profiles, the
// interfaces), and the ways to change it -- each through Safe Mode, so it
// can be undone, with an error box when it fails.
//
class Context : public QObject
{
    Q_OBJECT

public:
    explicit Context(QWidget *window);

    QWidget *window() const { return m_window; }
    bool isRoot() const;

    Firewall::Config fw;
    Nft::Ruleset ruleset;
    Dnsmasq::Config dhcp;
    QList<NmCfg::Connection> profiles;
    bool nmAvailable = false;
    QList<Net::Link> links;

    void loadFirewall();
    void loadNetwork();
    void loadDhcp();
    void loadAll();

    QStringList interfaceNames(bool withLoopback = false) const;
    const NmCfg::Connection *profileFor(const QString &iface) const;

    /// Saves and loads LinuxCP's own table (fw) -- with Safe Mode's backup
    /// first. On failure fw is read back from its file.
    bool applyFirewall();
    /// A change to another table, by handle.
    bool changeRuleset(const std::function<Cmd::Result()> &op, const QString &what);
    bool applyDhcp();
    /// nmcli connection modify +/-property value, then reapply; undone by
    /// the opposite.
    bool changeProfile(const NmCfg::Connection &c, const QString &property, const QString &value, bool add);
    /// Runs \a op; \a undo is what Safe Mode would run to take it back.
    bool change(const std::function<Cmd::Result()> &op, const QString &what, const QString &undoProgram = QString(),
                const QStringList &undoArgs = {});

    /// An error box when \a r failed; true when it did not.
    bool check(const Cmd::Result &r, const QString &what);

signals:
    void firewallChanged();
    void networkChanged();
    void dhcpChanged();

private:
    QWidget *m_window;
};
