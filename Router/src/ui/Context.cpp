#include "ui/Context.h"

#include "core/SafeMode.h"
#include "lcp/Elevation.h"
#include "ui/Widgets.h"

#include <QFileInfo>

Context::Context(QWidget *window)
    : QObject(window),
      m_window(window)
{
}

bool Context::isRoot() const
{
    return Lcp::isRoot();
}

void Context::loadFirewall()
{
    fw = Firewall::load();
    ruleset = Nft::load();
    Firewall::takeCounters(fw, ruleset);
}

void Context::loadNetwork()
{
    nmAvailable = NmCfg::available();
    profiles = nmAvailable ? NmCfg::connections() : QList<NmCfg::Connection>();
    links = Net::links();
}

void Context::loadDhcp()
{
    dhcp = Dnsmasq::load();
}

void Context::loadAll()
{
    loadFirewall();
    loadNetwork();
    loadDhcp();
}

QStringList Context::interfaceNames(bool withLoopback) const
{
    QStringList out;
    for (const Net::Link &l : links)
        if (withLoopback || l.linkType != QLatin1String("loopback"))
            out << l.name;
    return out;
}

const NmCfg::Connection *Context::profileFor(const QString &iface) const
{
    return NmCfg::forInterface(profiles, iface);
}

bool Context::check(const Cmd::Result &r, const QString &what)
{
    if (r.ok())
        return true;
    Ui::error(m_window, what, r.message());
    return false;
}

bool Context::applyFirewall()
{
    SafeMode *safe = SafeMode::instance();
    if (safe->isActive()) {
        safe->firewallChange();
        safe->backupFile(Firewall::configFile());
        safe->backupFile(Firewall::scriptFile());
        const QString unit = Cmd::unitDir() + u'/' + Firewall::unitName();
        safe->backupFile(unit);
        const bool wasEnabled = Firewall::bootEnabled();
        safe->addUndo(QStringLiteral("systemctl"), {wasEnabled ? QStringLiteral("enable") : QStringLiteral("disable"), Firewall::unitName()});
    }
    QString error;
    const bool ok = Firewall::apply(fw, true, &error);
    if (!ok)
        Ui::error(m_window, QStringLiteral("Firewall"), QStringLiteral("The firewall was not changed:\n\n%1").arg(error));
    safe->changed();
    loadFirewall();
    emit firewallChanged();
    return ok;
}

bool Context::changeRuleset(const std::function<Cmd::Result()> &op, const QString &what)
{
    SafeMode::instance()->firewallChange();
    const Cmd::Result r = op();
    const bool ok = check(r, what);
    SafeMode::instance()->changed();
    // A table taken over is saved again, so the change survives a reboot.
    if (ok && !fw.adopted.isEmpty()) {
        QString error;
        Firewall::Config own = Firewall::load();
        Firewall::persist(own, &error);
    }
    loadFirewall();
    emit firewallChanged();
    return ok;
}

bool Context::applyDhcp()
{
    SafeMode *safe = SafeMode::instance();
    if (safe->isActive()) {
        safe->backupFile(Dnsmasq::configFile());
        safe->backupFile(Dnsmasq::confFile());
        safe->addUndo(QStringLiteral("systemctl"), {QStringLiteral("try-restart"), Dnsmasq::unitName()});
    }
    QString error;
    const bool ok = Dnsmasq::apply(dhcp, &error);
    if (!ok)
        Ui::error(m_window, QStringLiteral("DHCP and DNS"), error);
    safe->changed();
    loadDhcp();
    emit dhcpChanged();
    return ok;
}

bool Context::changeProfile(const NmCfg::Connection &c, const QString &property, const QString &value, bool add)
{
    const Cmd::Result r = NmCfg::changeList(c, property, value, add);
    if (!check(r, QStringLiteral("NetworkManager profile %1").arg(c.name)))
        return false;
    SafeMode *safe = SafeMode::instance();
    // Undo lines run newest first: the profile back, then put into effect.
    const bool live = c.active && !c.device.isEmpty();
    if (live)
        safe->addUndo(QStringLiteral("nmcli"), {QStringLiteral("device"), QStringLiteral("reapply"), c.device});
    safe->addUndo(QStringLiteral("nmcli"), {QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), c.uuid,
                                            (add ? u'-' : u'+') + property, value});
    if (live)
        check(NmCfg::reapply(c.device), QStringLiteral("Apply to %1").arg(c.device));
    safe->changed();
    loadNetwork();
    emit networkChanged();
    return true;
}

bool Context::change(const std::function<Cmd::Result()> &op, const QString &what, const QString &undoProgram, const QStringList &undoArgs)
{
    const Cmd::Result r = op();
    const bool ok = check(r, what);
    if (ok && !undoProgram.isEmpty())
        SafeMode::instance()->addUndo(undoProgram, undoArgs);
    SafeMode::instance()->changed();
    loadNetwork();
    emit networkChanged();
    return ok;
}
