#include "core/Net.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>

namespace {

QJsonArray ipJson(const QStringList &args)
{
    QStringList a{QStringLiteral("-j")};
    a << args;
    return QJsonDocument::fromJson(Cmd::read("ip", a).out).array();
}

QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isDouble() ? QString::number(v.toInteger()) : v.toString();
}

} // namespace

QString Net::Link::typeText() const
{
    if (linkType == QLatin1String("loopback"))
        return QStringLiteral("Loopback");
    if (kind == QLatin1String("vlan"))
        return QStringLiteral("VLAN");
    if (kind == QLatin1String("bridge"))
        return QStringLiteral("Bridge");
    if (kind == QLatin1String("bond"))
        return QStringLiteral("Bonding");
    if (kind == QLatin1String("wireguard"))
        return QStringLiteral("WireGuard");
    if (kind == QLatin1String("dummy"))
        return QStringLiteral("Dummy");
    if (kind == QLatin1String("veth"))
        return QStringLiteral("Virtual Ethernet");
    if (kind == QLatin1String("tun"))
        return QStringLiteral("Tunnel (tun/tap)");
    if (kind == QLatin1String("macvlan") || kind == QLatin1String("ipvlan"))
        return kind;
    if (!kind.isEmpty())
        return kind;
    if (QFileInfo::exists(QStringLiteral("/sys/class/net/%1/wireless").arg(name)))
        return QStringLiteral("Wireless");
    return linkType == QLatin1String("ether") ? QStringLiteral("Ethernet") : linkType;
}

QList<Net::Link> Net::links()
{
    QList<Link> out;
    QMap<int, QString> names;
    const QJsonArray arr = ipJson({QStringLiteral("-s"), QStringLiteral("-d"), QStringLiteral("link"), QStringLiteral("show")});
    for (const QJsonValue &v : arr)
        names.insert(v.toObject().value(QStringLiteral("ifindex")).toInt(), v.toObject().value(QStringLiteral("ifname")).toString());
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Link l;
        l.index = o.value(QStringLiteral("ifindex")).toInt();
        l.name = str(o, "ifname");
        l.linkType = str(o, "link_type");
        l.mac = str(o, "address");
        l.mtu = o.value(QStringLiteral("mtu")).toInt();
        l.operstate = str(o, "operstate");
        l.master = str(o, "master");
        const QJsonArray flags = o.value(QStringLiteral("flags")).toArray();
        l.up = flags.contains(QStringLiteral("UP"));
        l.running = flags.contains(QStringLiteral("LOWER_UP"));
        const QJsonObject info = o.value(QStringLiteral("linkinfo")).toObject();
        l.kind = str(info, "info_kind");
        if (l.kind == QLatin1String("vlan"))
            l.vlanId = info.value(QStringLiteral("info_data")).toObject().value(QStringLiteral("id")).toInt();
        if (o.contains(QStringLiteral("link")))
            l.parent = str(o, "link");
        else if (o.contains(QStringLiteral("link_index")))
            l.parent = names.value(o.value(QStringLiteral("link_index")).toInt());
        const QJsonObject stats = o.value(QStringLiteral("stats64")).toObject();
        const QJsonObject rx = stats.value(QStringLiteral("rx")).toObject(), tx = stats.value(QStringLiteral("tx")).toObject();
        l.rxBytes = rx.value(QStringLiteral("bytes")).toInteger();
        l.rxPackets = rx.value(QStringLiteral("packets")).toInteger();
        l.rxErrors = rx.value(QStringLiteral("errors")).toInteger();
        l.rxDropped = rx.value(QStringLiteral("dropped")).toInteger();
        l.txBytes = tx.value(QStringLiteral("bytes")).toInteger();
        l.txPackets = tx.value(QStringLiteral("packets")).toInteger();
        l.txErrors = tx.value(QStringLiteral("errors")).toInteger();
        l.txDropped = tx.value(QStringLiteral("dropped")).toInteger();
        out << l;
    }
    return out;
}

QList<Net::Address> Net::addresses()
{
    QList<Address> out;
    for (const QJsonValue &v : ipJson({QStringLiteral("addr"), QStringLiteral("show")})) {
        const QJsonObject o = v.toObject();
        for (const QJsonValue &a : o.value(QStringLiteral("addr_info")).toArray()) {
            const QJsonObject ai = a.toObject();
            Address ad;
            ad.interface = str(o, "ifname");
            ad.family = str(ai, "family");
            ad.address = QStringLiteral("%1/%2").arg(str(ai, "local")).arg(ai.value(QStringLiteral("prefixlen")).toInt());
            ad.scope = str(ai, "scope");
            ad.dynamic = ai.value(QStringLiteral("dynamic")).toBool();
            ad.label = str(ai, "label");
            if (ai.contains(QStringLiteral("valid_life_time")))
                ad.validLifetime = ai.value(QStringLiteral("valid_life_time")).toInteger();
            out << ad;
        }
    }
    return out;
}

QList<Net::Route> Net::routes()
{
    QList<Route> out;
    for (const char *fam : {"-4", "-6"}) {
        for (const QJsonValue &v : ipJson({QLatin1String(fam), QStringLiteral("route"), QStringLiteral("show"), QStringLiteral("table"), QStringLiteral("all")})) {
            const QJsonObject o = v.toObject();
            Route r;
            r.family = QLatin1String(fam) == QLatin1String("-4") ? QStringLiteral("inet") : QStringLiteral("inet6");
            r.destination = str(o, "dst");
            r.gateway = str(o, "gateway");
            r.interface = str(o, "dev");
            // "ip route add" without "proto" is "boot", which -j leaves out.
            r.protocol = o.contains(QStringLiteral("protocol")) ? str(o, "protocol") : QStringLiteral("boot");
            r.scope = str(o, "scope");
            r.type = o.contains(QStringLiteral("type")) ? str(o, "type") : QStringLiteral("unicast");
            r.table = o.contains(QStringLiteral("table")) ? str(o, "table") : QStringLiteral("main");
            r.source = str(o, "prefsrc");
            r.metric = o.value(QStringLiteral("metric")).toInt();
            // The kernel's own local and broadcast routes and IPv6 multicast:
            // there in table local, not what one manages.
            if (r.table == QLatin1String("local") || r.type == QLatin1String("multicast"))
                continue;
            out << r;
        }
    }
    return out;
}

QList<Net::PolicyRule> Net::policyRules()
{
    QList<PolicyRule> out;
    for (const char *fam : {"-4", "-6"}) {
        for (const QJsonValue &v : ipJson({QLatin1String(fam), QStringLiteral("rule"), QStringLiteral("show")})) {
            const QJsonObject o = v.toObject();
            PolicyRule r;
            r.family = QLatin1String(fam) == QLatin1String("-4") ? QStringLiteral("inet") : QStringLiteral("inet6");
            r.priority = o.value(QStringLiteral("priority")).toInt();
            r.from = str(o, "src");
            if (o.contains(QStringLiteral("srclen")))
                r.from += QStringLiteral("/%1").arg(o.value(QStringLiteral("srclen")).toInt());
            r.to = str(o, "dst");
            if (o.contains(QStringLiteral("dstlen")))
                r.to += QStringLiteral("/%1").arg(o.value(QStringLiteral("dstlen")).toInt());
            r.iif = str(o, "iif");
            r.oif = str(o, "oif");
            r.fwmark = str(o, "fwmark");
            r.table = str(o, "table");
            r.action = str(o, "action");
            out << r;
        }
    }
    return out;
}

QList<Net::Neighbor> Net::neighbors()
{
    QList<Neighbor> out;
    for (const QJsonValue &v : ipJson({QStringLiteral("neigh"), QStringLiteral("show")})) {
        const QJsonObject o = v.toObject();
        Neighbor n;
        n.address = str(o, "dst");
        n.mac = str(o, "lladdr");
        n.interface = str(o, "dev");
        QStringList states;
        for (const QJsonValue &s : o.value(QStringLiteral("state")).toArray())
            states << s.toString();
        n.state = states.join(u' ');
        out << n;
    }
    return out;
}

QList<Net::Qdisc> Net::qdiscs()
{
    QList<Qdisc> out;
    const QJsonArray arr = QJsonDocument::fromJson(Cmd::read("tc", {QStringLiteral("-j"), QStringLiteral("-s"), QStringLiteral("qdisc"), QStringLiteral("show")}).out).array();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Qdisc q;
        q.interface = str(o, "dev");
        q.kind = str(o, "kind");
        q.handle = str(o, "handle");
        q.parent = o.value(QStringLiteral("root")).toBool() ? QStringLiteral("root") : str(o, "parent");
        const QJsonObject opts = o.value(QStringLiteral("options")).toObject();
        if (opts.contains(QStringLiteral("bandwidth")))
            q.rate = rate(double(opts.value(QStringLiteral("bandwidth")).toInteger()) * 8);
        else if (opts.contains(QStringLiteral("rate")))
            q.rate = rate(double(opts.value(QStringLiteral("rate")).toInteger()) * 8);
        q.bytes = o.value(QStringLiteral("bytes")).toInteger();
        q.packets = o.value(QStringLiteral("packets")).toInteger();
        q.drops = o.value(QStringLiteral("drops")).toInteger();
        out << q;
    }
    return out;
}

const QList<Net::Setting> &Net::settings()
{
    static const QList<Setting> list{
        {QStringLiteral("net.ipv4.ip_forward"), QStringLiteral("IPv4 forwarding (routing)"),
         QStringLiteral("Pass IPv4 packets between interfaces: what makes this machine a router.")},
        {QStringLiteral("net.ipv6.conf.all.forwarding"), QStringLiteral("IPv6 forwarding (routing)"),
         QStringLiteral("Pass IPv6 packets between interfaces. Note: with it on, interfaces stop taking router advertisements unless accept_ra is 2.")},
        {QStringLiteral("net.ipv4.conf.all.rp_filter"), QStringLiteral("Reverse path filter"),
         QStringLiteral("0 off, 1 strict (drop packets that would not be answered through the interface they came in on), 2 loose.")},
        {QStringLiteral("net.ipv4.conf.all.accept_redirects"), QStringLiteral("Accept ICMP redirects (IPv4)"),
         QStringLiteral("Let other routers change this machine's routes; usually off on a router.")},
        {QStringLiteral("net.ipv4.conf.all.send_redirects"), QStringLiteral("Send ICMP redirects (IPv4)"),
         QStringLiteral("Tell hosts about a better gateway on their own network.")},
        {QStringLiteral("net.ipv4.icmp_echo_ignore_all"), QStringLiteral("Ignore ping (IPv4)"),
         QStringLiteral("Do not answer ICMP echo requests at all.")},
        {QStringLiteral("net.ipv4.tcp_syncookies"), QStringLiteral("TCP SYN cookies"),
         QStringLiteral("Keep accepting connections under a SYN flood.")},
        {QStringLiteral("net.netfilter.nf_conntrack_max"), QStringLiteral("Connection tracking table size"),
         QStringLiteral("How many connections the firewall can follow at once (when connection tracking is loaded).")},
    };
    return list;
}

QString Net::sysctl(const QString &key)
{
    const QByteArray v = Cmd::readFile(QStringLiteral("/proc/sys/") + QString(key).replace(u'.', u'/'));
    return QString::fromUtf8(v).trimmed();
}

QString Net::sysctlFile()
{
    return Cmd::sysctlDir() + QStringLiteral("/90-linuxcp-router.conf");
}

Cmd::Result Net::setSysctl(const QString &key, const QString &value, bool persist)
{
    Cmd::Result r = Cmd::change("sysctl", {QStringLiteral("-w"), QStringLiteral("%1=%2").arg(key, value)});
    if (!r.ok() || !persist)
        return r;
    // The file keeps one line per key, the latest value.
    QStringList lines;
    bool found = false;
    for (const QString &line : QString::fromUtf8(Cmd::readFile(sysctlFile())).split(u'\n')) {
        if (line.section(u'=', 0, 0).trimmed() == key) {
            lines << QStringLiteral("%1 = %2").arg(key, value);
            found = true;
        } else if (!line.isEmpty()) {
            lines << line;
        }
    }
    if (lines.isEmpty())
        lines << QStringLiteral("# Written by the LinuxCP Router tool (IP > Settings).");
    if (!found)
        lines << QStringLiteral("%1 = %2").arg(key, value);
    QString error;
    if (!Cmd::writeFile(sysctlFile(), (lines.join(u'\n') + u'\n').toUtf8(), &error)) {
        r.code = 1;
        r.err = error;
    }
    return r;
}

Cmd::Result Net::addAddress(const QString &iface, const QString &address)
{
    return Cmd::change("ip", {QStringLiteral("addr"), QStringLiteral("add"), address, QStringLiteral("dev"), iface});
}

Cmd::Result Net::deleteAddress(const QString &iface, const QString &address)
{
    return Cmd::change("ip", {QStringLiteral("addr"), QStringLiteral("del"), address, QStringLiteral("dev"), iface});
}

QStringList Net::routeArgs(const Route &r)
{
    QStringList a;
    if (r.type != QLatin1String("unicast") && !r.type.isEmpty())
        a << r.type;
    a << (r.destination.isEmpty() ? QStringLiteral("default") : r.destination);
    if (!r.gateway.isEmpty())
        a << QStringLiteral("via") << r.gateway;
    if (!r.interface.isEmpty())
        a << QStringLiteral("dev") << r.interface;
    if (r.metric > 0)
        a << QStringLiteral("metric") << QString::number(r.metric);
    if (!r.table.isEmpty() && r.table != QLatin1String("main"))
        a << QStringLiteral("table") << r.table;
    if (!r.source.isEmpty())
        a << QStringLiteral("src") << r.source;
    return a;
}

Cmd::Result Net::addRoute(const Route &r)
{
    QStringList a{r.family == QLatin1String("inet6") ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("route"), QStringLiteral("add")};
    a << routeArgs(r);
    return Cmd::change("ip", a);
}

Cmd::Result Net::deleteRoute(const Route &r)
{
    QStringList a{r.family == QLatin1String("inet6") ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("route"), QStringLiteral("del")};
    a << routeArgs(r);
    return Cmd::change("ip", a);
}

Cmd::Result Net::addNeighbor(const QString &iface, const QString &address, const QString &mac)
{
    return Cmd::change("ip", {QStringLiteral("neigh"), QStringLiteral("replace"), address, QStringLiteral("lladdr"), mac,
                              QStringLiteral("dev"), iface, QStringLiteral("nud"), QStringLiteral("permanent")});
}

Cmd::Result Net::deleteNeighbor(const QString &iface, const QString &address)
{
    return Cmd::change("ip", {QStringLiteral("neigh"), QStringLiteral("del"), address, QStringLiteral("dev"), iface});
}

Cmd::Result Net::setLinkUp(const QString &iface, bool up)
{
    return Cmd::change("ip", {QStringLiteral("link"), QStringLiteral("set"), iface, up ? QStringLiteral("up") : QStringLiteral("down")});
}

Cmd::Result Net::setMtu(const QString &iface, int mtu)
{
    return Cmd::change("ip", {QStringLiteral("link"), QStringLiteral("set"), iface, QStringLiteral("mtu"), QString::number(mtu)});
}

QString Net::bytes(quint64 n)
{
    const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = double(n);
    int u = 0;
    while (v >= 1024 && u < 4) {
        v /= 1024;
        ++u;
    }
    return u == 0 ? QStringLiteral("%1 B").arg(n) : QStringLiteral("%1 %2").arg(v, 0, 'f', v < 10 ? 2 : 1).arg(QLatin1String(units[u]));
}

QString Net::rate(double bps)
{
    const char *units[] = {"bit/s", "kbit/s", "Mbit/s", "Gbit/s"};
    int u = 0;
    while (bps >= 1000 && u < 3) {
        bps /= 1000;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(bps, 0, 'f', u == 0 || bps >= 100 ? 0 : 1).arg(QLatin1String(units[u]));
}

QString Net::queuesFile()
{
    return Cmd::configDir() + QStringLiteral("/queues.json");
}

QString Net::queuesScript()
{
    return Cmd::configDir() + QStringLiteral("/queues.sh");
}

QList<Net::QueueLimit> Net::queueLimits()
{
    QList<QueueLimit> out;
    for (const QJsonValue &v : QJsonDocument::fromJson(Cmd::readFile(queuesFile())).array()) {
        const QJsonObject o = v.toObject();
        QueueLimit q;
        q.interface = o.value(QStringLiteral("interface")).toString();
        q.kind = o.value(QStringLiteral("kind")).toString(QStringLiteral("cake"));
        q.bandwidth = o.value(QStringLiteral("bandwidth")).toString();
        out << q;
    }
    return out;
}

QStringList Net::tcArgs(const QueueLimit &q)
{
    QStringList a{QStringLiteral("qdisc"), QStringLiteral("replace"), QStringLiteral("dev"), q.interface, QStringLiteral("root")};
    if (q.kind == QLatin1String("tbf"))
        a << QStringLiteral("tbf") << QStringLiteral("rate") << q.bandwidth << QStringLiteral("burst") << QStringLiteral("64kb")
          << QStringLiteral("latency") << QStringLiteral("50ms");
    else if (q.kind == QLatin1String("cake") && !q.bandwidth.isEmpty())
        a << QStringLiteral("cake") << QStringLiteral("bandwidth") << q.bandwidth;
    else
        a << q.kind;
    return a;
}

bool Net::saveQueueLimits(const QList<QueueLimit> &list, QString *error)
{
    QJsonArray arr;
    QStringList sh{QStringLiteral("#!/bin/sh"), QStringLiteral("# LinuxCP Router: the queues (Queues page). Written by the Router tool.")};
    const QString tc = Cmd::tool("tc").isEmpty() ? QStringLiteral("/usr/sbin/tc") : Cmd::tool("tc");
    for (const QueueLimit &q : list) {
        arr << QJsonObject{{QStringLiteral("interface"), q.interface}, {QStringLiteral("kind"), q.kind}, {QStringLiteral("bandwidth"), q.bandwidth}};
        sh << Cmd::commandLine(tc, tcArgs(q)) + QStringLiteral(" || true");
    }
    if (!Cmd::writeFile(queuesFile(), QJsonDocument(arr).toJson(), error))
        return false;
    if (!Cmd::writeFile(queuesScript(), (sh.join(u'\n') + u'\n').toUtf8(), error, 0755))
        return false;
    const QString unit = Cmd::unitDir() + QStringLiteral("/linuxcp-queues.service");
    if (!list.isEmpty() && !QFileInfo::exists(unit)) {
        const QString text = QStringLiteral("# Written by the LinuxCP Router tool: sets its queues at boot.\n"
                                            "[Unit]\nDescription=LinuxCP queues (bandwidth limits)\n"
                                            "After=network-online.target\nWants=network-online.target\n\n"
                                            "[Service]\nType=oneshot\nRemainAfterExit=yes\nExecStart=/bin/sh %1\n\n"
                                            "[Install]\nWantedBy=multi-user.target\n")
                                 .arg(queuesScript());
        if (!Cmd::writeFile(unit, text.toUtf8(), error))
            return false;
        Cmd::change("systemctl", {QStringLiteral("daemon-reload")});
    }
    if (QFileInfo::exists(unit))
        Cmd::change("systemctl", {list.isEmpty() ? QStringLiteral("disable") : QStringLiteral("enable"), QStringLiteral("linuxcp-queues.service")});
    return true;
}
