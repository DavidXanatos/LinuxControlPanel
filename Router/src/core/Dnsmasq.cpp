#include "core/Dnsmasq.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <pwd.h>

namespace {

QString tag(const QString &name)
{
    QString t = name;
    t.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")), QStringLiteral("_"));
    return t.isEmpty() ? QStringLiteral("lan") : t;
}

QJsonArray strings(const QStringList &l)
{
    QJsonArray a;
    for (const QString &s : l)
        a << s;
    return a;
}

QStringList strings(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &s : v.toArray())
        out << s.toString();
    return out;
}

} // namespace

QString Dnsmasq::configFile()
{
    return Cmd::configDir() + QStringLiteral("/dhcp-dns.json");
}

QString Dnsmasq::confFile()
{
    return Cmd::configDir() + QStringLiteral("/dnsmasq.conf");
}

QString Dnsmasq::leaseFile()
{
    return Cmd::stateDir() + QStringLiteral("/dnsmasq.leases");
}

QString Dnsmasq::unitName()
{
    return QStringLiteral("linuxcp-dnsmasq.service");
}

Dnsmasq::Config Dnsmasq::load()
{
    Config c;
    const QJsonObject o = QJsonDocument::fromJson(Cmd::readFile(configFile())).object();
    if (o.isEmpty())
        return c;
    c.enabled = o.value(QStringLiteral("enabled")).toBool();
    c.dns = o.value(QStringLiteral("dns")).toBool(true);
    c.allowRemote = o.value(QStringLiteral("allowRemote")).toBool();
    c.upstream = strings(o.value(QStringLiteral("upstream")));
    c.cacheSize = o.value(QStringLiteral("cacheSize")).toInt(1000);
    c.localDomain = o.value(QStringLiteral("localDomain")).toString();
    c.authoritative = o.value(QStringLiteral("authoritative")).toBool(true);
    c.logDhcp = o.value(QStringLiteral("logDhcp")).toBool();
    for (const QJsonValue &v : o.value(QStringLiteral("staticDns")).toArray()) {
        const QJsonObject e = v.toObject();
        c.staticDns << DnsEntry{e.value(QStringLiteral("name")).toString(), e.value(QStringLiteral("address")).toString(),
                                e.value(QStringLiteral("cname")).toBool(), e.value(QStringLiteral("comment")).toString()};
    }
    for (const QJsonValue &v : o.value(QStringLiteral("servers")).toArray()) {
        const QJsonObject e = v.toObject();
        DhcpServer s;
        s.name = e.value(QStringLiteral("name")).toString();
        s.interface = e.value(QStringLiteral("interface")).toString();
        s.rangeStart = e.value(QStringLiteral("rangeStart")).toString();
        s.rangeEnd = e.value(QStringLiteral("rangeEnd")).toString();
        s.netmask = e.value(QStringLiteral("netmask")).toString();
        s.leaseTime = e.value(QStringLiteral("leaseTime")).toString(QStringLiteral("12h"));
        s.gateway = e.value(QStringLiteral("gateway")).toString();
        s.dnsServers = strings(e.value(QStringLiteral("dnsServers")));
        s.domain = e.value(QStringLiteral("domain")).toString();
        s.disabled = e.value(QStringLiteral("disabled")).toBool();
        c.servers << s;
    }
    for (const QJsonValue &v : o.value(QStringLiteral("leases")).toArray()) {
        const QJsonObject e = v.toObject();
        c.leases << StaticLease{e.value(QStringLiteral("mac")).toString(), e.value(QStringLiteral("address")).toString(),
                                e.value(QStringLiteral("hostname")).toString(), e.value(QStringLiteral("server")).toString(),
                                e.value(QStringLiteral("comment")).toString()};
    }
    return c;
}

bool Dnsmasq::save(const Config &c, QString *error)
{
    QJsonObject o;
    o.insert(QStringLiteral("enabled"), c.enabled);
    o.insert(QStringLiteral("dns"), c.dns);
    o.insert(QStringLiteral("allowRemote"), c.allowRemote);
    o.insert(QStringLiteral("upstream"), strings(c.upstream));
    o.insert(QStringLiteral("cacheSize"), c.cacheSize);
    o.insert(QStringLiteral("localDomain"), c.localDomain);
    o.insert(QStringLiteral("authoritative"), c.authoritative);
    o.insert(QStringLiteral("logDhcp"), c.logDhcp);
    QJsonArray dns;
    for (const DnsEntry &e : c.staticDns)
        dns << QJsonObject{{QStringLiteral("name"), e.name}, {QStringLiteral("address"), e.address},
                           {QStringLiteral("cname"), e.cname}, {QStringLiteral("comment"), e.comment}};
    o.insert(QStringLiteral("staticDns"), dns);
    QJsonArray servers;
    for (const DhcpServer &s : c.servers)
        servers << QJsonObject{{QStringLiteral("name"), s.name},           {QStringLiteral("interface"), s.interface},
                               {QStringLiteral("rangeStart"), s.rangeStart}, {QStringLiteral("rangeEnd"), s.rangeEnd},
                               {QStringLiteral("netmask"), s.netmask},     {QStringLiteral("leaseTime"), s.leaseTime},
                               {QStringLiteral("gateway"), s.gateway},     {QStringLiteral("dnsServers"), strings(s.dnsServers)},
                               {QStringLiteral("domain"), s.domain},       {QStringLiteral("disabled"), s.disabled}};
    o.insert(QStringLiteral("servers"), servers);
    QJsonArray leases;
    for (const StaticLease &l : c.leases)
        leases << QJsonObject{{QStringLiteral("mac"), l.mac},       {QStringLiteral("address"), l.address},
                              {QStringLiteral("hostname"), l.hostname}, {QStringLiteral("server"), l.server},
                              {QStringLiteral("comment"), l.comment}};
    o.insert(QStringLiteral("leases"), leases);
    return Cmd::writeFile(configFile(), QJsonDocument(o).toJson(QJsonDocument::Indented), error, 0644);
}

QString Dnsmasq::conf(const Config &c)
{
    QStringList l;
    l << QStringLiteral("# LinuxCP Router: DHCP and DNS. Written by the Router tool (IP > DHCP Server,");
    l << QStringLiteral("# IP > DNS); changes made here are overwritten.");
    // Only the interfaces asked for, and leave the others to whoever else
    // runs a dnsmasq (NetworkManager for shared connections).
    l << QStringLiteral("bind-dynamic");
    // The account dnsmasq drops to (Debian's dnsmasq-base makes "dnsmasq").
    l << (::getpwnam("dnsmasq") ? QStringLiteral("user=dnsmasq") : QStringLiteral("user=nobody")) << QStringLiteral("group=nogroup");
    if (!c.dns) {
        l << QStringLiteral("port=0");
    } else {
        if (c.upstream.isEmpty()) {
            l << QStringLiteral("resolv-file=/etc/resolv.conf");
        } else {
            l << QStringLiteral("no-resolv");
            for (const QString &s : c.upstream)
                l << QStringLiteral("server=%1").arg(s);
        }
        l << QStringLiteral("cache-size=%1").arg(c.cacheSize);
        l << QStringLiteral("domain-needed") << QStringLiteral("bogus-priv");
        if (!c.localDomain.isEmpty())
            l << QStringLiteral("domain=%1").arg(c.localDomain) << QStringLiteral("local=/%1/").arg(c.localDomain)
              << QStringLiteral("expand-hosts");
        for (const DnsEntry &e : c.staticDns) {
            if (e.name.isEmpty() || e.address.isEmpty())
                continue;
            l << (e.cname ? QStringLiteral("cname=%1,%2").arg(e.name, e.address) : QStringLiteral("host-record=%1,%2").arg(e.name, e.address));
        }
    }
    // Where to listen: this machine, the DHCP servers' interfaces, or all.
    QSet<QString> ifaces;
    for (const DhcpServer &s : c.servers)
        if (!s.disabled && !s.interface.isEmpty())
            ifaces.insert(s.interface);
    if (!(c.dns && c.allowRemote)) {
        l << QStringLiteral("interface=lo");
        QStringList sorted(ifaces.begin(), ifaces.end());
        sorted.sort();
        for (const QString &i : sorted)
            l << QStringLiteral("interface=%1").arg(i);
    }
    bool dhcp = false;
    for (const DhcpServer &s : c.servers) {
        if (s.disabled || s.rangeStart.isEmpty())
            continue;
        dhcp = true;
        const QString t = tag(s.name);
        QString range = QStringLiteral("dhcp-range=set:%1,%2,%3").arg(t, s.rangeStart, s.rangeEnd.isEmpty() ? s.rangeStart : s.rangeEnd);
        if (!s.netmask.isEmpty() && !s.rangeStart.contains(u':'))
            range += u',' + s.netmask;
        if (!s.leaseTime.isEmpty())
            range += u',' + s.leaseTime;
        l << range;
        if (!s.gateway.isEmpty())
            l << QStringLiteral("dhcp-option=tag:%1,option:router,%2").arg(t, s.gateway);
        if (!s.dnsServers.isEmpty())
            l << QStringLiteral("dhcp-option=tag:%1,option:dns-server,%2").arg(t, s.dnsServers.join(u','));
        if (!s.domain.isEmpty())
            l << QStringLiteral("dhcp-option=tag:%1,option:domain-name,%2").arg(t, s.domain);
    }
    for (const StaticLease &s : c.leases) {
        if (s.mac.isEmpty() || s.address.isEmpty())
            continue;
        QString h = QStringLiteral("dhcp-host=%1,%2").arg(s.mac, s.address);
        if (!s.hostname.isEmpty())
            h += u',' + s.hostname;
        l << h;
    }
    if (dhcp) {
        l << QStringLiteral("dhcp-leasefile=%1").arg(leaseFile());
        if (c.authoritative)
            l << QStringLiteral("dhcp-authoritative");
        if (c.logDhcp)
            l << QStringLiteral("log-dhcp");
    }
    return l.join(u'\n') + u'\n';
}

bool Dnsmasq::apply(const Config &c, QString *error)
{
    if (!save(c, error))
        return false;
    const QString text = conf(c);
    if (!Cmd::writeFile(confFile(), text.toUtf8(), error))
        return false;
    QDir().mkpath(Cmd::stateDir());
    const Cmd::Result test = Cmd::read("dnsmasq", {QStringLiteral("--test"), QStringLiteral("--conf-file=%1").arg(confFile())});
    if (!test.ok()) {
        if (error)
            *error = QStringLiteral("dnsmasq does not accept the settings: %1").arg(test.message());
        return false;
    }
    const QString unit = Cmd::unitDir() + u'/' + unitName();
    if (c.enabled && !QFileInfo::exists(unit)) {
        const QString u = QStringLiteral(
                              "# Written by the LinuxCP Router tool: its DHCP and DNS server.\n"
                              "[Unit]\n"
                              "Description=LinuxCP DHCP and DNS server (dnsmasq)\n"
                              "Documentation=file:%1\n"
                              "After=network.target\n"
                              "Wants=network-online.target\n\n"
                              "[Service]\n"
                              "Type=simple\n"
                              "ExecStartPre=%2 --test --conf-file=%1\n"
                              "ExecStart=%2 --keep-in-foreground --conf-file=%1 --pid-file\n"
                              "ExecReload=/bin/kill -HUP $MAINPID\n"
                              "Restart=on-failure\n\n"
                              "[Install]\n"
                              "WantedBy=multi-user.target\n")
                              .arg(confFile(), Cmd::tool("dnsmasq").isEmpty() ? QStringLiteral("/usr/sbin/dnsmasq") : Cmd::tool("dnsmasq"));
        if (!Cmd::writeFile(unit, u.toUtf8(), error))
            return false;
        Cmd::change("systemctl", {QStringLiteral("daemon-reload")});
    }
    if (c.enabled) {
        Cmd::change("systemctl", {QStringLiteral("enable"), unitName()});
        const Cmd::Result r = Cmd::change("systemctl", {QStringLiteral("restart"), unitName()});
        if (!r.ok()) {
            if (error)
                *error = QStringLiteral("The service did not start: %1").arg(r.message());
            return false;
        }
    } else if (QFileInfo::exists(unit)) {
        Cmd::change("systemctl", {QStringLiteral("disable"), QStringLiteral("--now"), unitName()});
    }
    return true;
}

QString Dnsmasq::serviceState()
{
    if (!QFileInfo::exists(Cmd::unitDir() + u'/' + unitName()))
        return QString();
    if (Cmd::testMode())
        return QStringLiteral("(test mode)");
    return QString::fromUtf8(Cmd::read("systemctl", {QStringLiteral("is-active"), unitName()}).out).trimmed();
}

QList<Dnsmasq::Lease> Dnsmasq::leases()
{
    QList<Lease> out;
    // "1700000000 aa:bb:cc:dd:ee:ff 192.168.88.10 laptop 01:aa:bb:..."
    for (const QString &line : QString::fromUtf8(Cmd::readFile(leaseFile())).split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = line.split(u' ');
        if (f.size() < 4 || f.at(0) == QLatin1String("duid"))
            continue;
        Lease l;
        const qint64 t = f.at(0).toLongLong();
        if (t > 0)
            l.expires = QDateTime::fromSecsSinceEpoch(t);
        l.mac = f.at(1);
        l.address = f.at(2);
        l.hostname = f.at(3) == QLatin1String("*") ? QString() : f.at(3);
        l.clientId = f.value(4) == QLatin1String("*") ? QString() : f.value(4);
        out << l;
    }
    return out;
}
