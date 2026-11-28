#include "core/NmCfg.h"

namespace {

/// nmcli -t: fields split at ':' that is not escaped as '\:'.
QStringList splitTerse(const QString &line)
{
    QStringList out;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == u'\\' && i + 1 < line.size()) {
            cur += line.at(++i);
        } else if (c == u':') {
            out << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    out << cur;
    return out;
}

QStringList listOf(const QString &v)
{
    QStringList out;
    for (const QString &p : v.split(u',', Qt::SkipEmptyParts))
        if (!p.trimmed().isEmpty() && p.trimmed() != QLatin1String("--"))
            out << p.trimmed();
    return out;
}

QString valueOf(const QString &v)
{
    return v == QLatin1String("--") ? QString() : v;
}

const QStringList &detailFields()
{
    static const QStringList f{
        QStringLiteral("connection.interface-name"), QStringLiteral("connection.master"), QStringLiteral("connection.slave-type"),
        QStringLiteral("connection.autoconnect"),    QStringLiteral("ipv4.method"),       QStringLiteral("ipv4.addresses"),
        QStringLiteral("ipv4.gateway"),              QStringLiteral("ipv4.routes"),       QStringLiteral("ipv4.dns"),
        QStringLiteral("ipv6.method"),               QStringLiteral("ipv6.addresses"),    QStringLiteral("ipv6.gateway"),
        QStringLiteral("ipv6.routes"),               QStringLiteral("ipv6.dns"),          QStringLiteral("tc.qdiscs"),
        QStringLiteral("vlan.parent"),               QStringLiteral("vlan.id"),
    };
    return f;
}

void apply(NmCfg::Connection &c, const QString &field, const QString &v)
{
    if (field == QLatin1String("connection.interface-name"))
        c.interfaceName = valueOf(v);
    else if (field == QLatin1String("connection.master"))
        c.master = valueOf(v);
    else if (field == QLatin1String("connection.slave-type"))
        c.slaveType = valueOf(v);
    else if (field == QLatin1String("connection.autoconnect"))
        c.autoconnect = v == QLatin1String("yes");
    else if (field == QLatin1String("ipv4.method"))
        c.ipv4Method = valueOf(v);
    else if (field == QLatin1String("ipv4.addresses"))
        c.ipv4Addresses = listOf(v);
    else if (field == QLatin1String("ipv4.gateway"))
        c.ipv4Gateway = valueOf(v);
    else if (field == QLatin1String("ipv4.routes"))
        c.ipv4Routes = listOf(v);
    else if (field == QLatin1String("ipv4.dns"))
        c.ipv4Dns = listOf(v);
    else if (field == QLatin1String("ipv6.method"))
        c.ipv6Method = valueOf(v);
    else if (field == QLatin1String("ipv6.addresses"))
        c.ipv6Addresses = listOf(v);
    else if (field == QLatin1String("ipv6.gateway"))
        c.ipv6Gateway = valueOf(v);
    else if (field == QLatin1String("ipv6.routes"))
        c.ipv6Routes = listOf(v);
    else if (field == QLatin1String("ipv6.dns"))
        c.ipv6Dns = listOf(v);
    else if (field == QLatin1String("tc.qdiscs"))
        c.tcQdiscs = valueOf(v);
    else if (field == QLatin1String("vlan.parent"))
        c.vlanParent = valueOf(v);
    else if (field == QLatin1String("vlan.id"))
        c.vlanId = v.toInt();
}

} // namespace

bool NmCfg::available()
{
    return Cmd::has("nmcli") && Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("general"), QStringLiteral("status")}).ok();
}

QList<NmCfg::Connection> NmCfg::connections()
{
    QList<Connection> out;
    const Cmd::Result r = Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("NAME,UUID,TYPE,DEVICE,ACTIVE"),
                                              QStringLiteral("connection"), QStringLiteral("show")});
    if (!r.ok())
        return out;
    for (const QString &line : QString::fromUtf8(r.out).split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() < 5)
            continue;
        Connection c;
        c.name = f.at(0);
        c.uuid = f.at(1);
        c.type = f.at(2);
        c.device = f.at(3);
        c.active = f.at(4) == QLatin1String("yes");
        // The details, all in one call; property by property when one of
        // them does not exist for this type.
        const Cmd::Result d = Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("-g"), detailFields().join(u','),
                                                  QStringLiteral("connection"), QStringLiteral("show"), QStringLiteral("uuid"), c.uuid});
        // -g: one value per line, in the order asked (':' escaped as '\:').
        QStringList values = d.ok() ? QString::fromUtf8(d.out).split(u'\n') : QStringList();
        if (values.size() == detailFields().size() + 1 && values.last().isEmpty())
            values.removeLast();
        for (QString &v : values)
            v.replace(QStringLiteral("\\:"), QStringLiteral(":"));
        if (values.size() == detailFields().size()) {
            for (int i = 0; i < values.size(); ++i)
                ::apply(c, detailFields().at(i), values.at(i));
        } else {
            for (const QString &field : detailFields()) {
                const Cmd::Result one = Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("-g"), field, QStringLiteral("connection"),
                                                            QStringLiteral("show"), QStringLiteral("uuid"), c.uuid});
                if (one.ok())
                    ::apply(c, field, QString::fromUtf8(one.out).trimmed().replace(QStringLiteral("\\:"), QStringLiteral(":")));
            }
        }
        out << c;
    }
    return out;
}

QList<NmCfg::Device> NmCfg::devices()
{
    QList<Device> out;
    const Cmd::Result r = Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE,STATE,CONNECTION"),
                                              QStringLiteral("device")});
    for (const QString &line : QString::fromUtf8(r.out).split(u'\n', Qt::SkipEmptyParts)) {
        const QStringList f = splitTerse(line);
        if (f.size() >= 4)
            out << Device{f.at(0), f.at(1), f.at(2), f.at(3)};
    }
    return out;
}

const NmCfg::Connection *NmCfg::forInterface(const QList<Connection> &list, const QString &iface)
{
    for (const Connection &c : list)
        if (c.active && c.device == iface)
            return &c;
    for (const Connection &c : list)
        if (c.interfaceName == iface)
            return &c;
    return nullptr;
}

Cmd::Result NmCfg::modify(const QString &uuid, const QStringList &propertyValues)
{
    QStringList a{QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), uuid};
    a << propertyValues;
    return Cmd::change("nmcli", a);
}

Cmd::Result NmCfg::reapply(const QString &device)
{
    Cmd::Result r = Cmd::change("nmcli", {QStringLiteral("device"), QStringLiteral("reapply"), device});
    return r;
}

Cmd::Result NmCfg::up(const QString &uuid)
{
    return Cmd::change("nmcli", {QStringLiteral("connection"), QStringLiteral("up"), QStringLiteral("uuid"), uuid});
}

Cmd::Result NmCfg::down(const QString &uuid)
{
    return Cmd::change("nmcli", {QStringLiteral("connection"), QStringLiteral("down"), QStringLiteral("uuid"), uuid});
}

Cmd::Result NmCfg::remove(const QString &uuid)
{
    return Cmd::change("nmcli", {QStringLiteral("connection"), QStringLiteral("delete"), QStringLiteral("uuid"), uuid});
}

Cmd::Result NmCfg::add(const QStringList &args)
{
    QStringList a{QStringLiteral("connection"), QStringLiteral("add")};
    a << args;
    return Cmd::change("nmcli", a);
}

Cmd::Result NmCfg::addVlan(const QString &name, const QString &parent, int id)
{
    return add({QStringLiteral("type"), QStringLiteral("vlan"), QStringLiteral("con-name"), name, QStringLiteral("ifname"), name,
                QStringLiteral("vlan.parent"), parent, QStringLiteral("vlan.id"), QString::number(id),
                QStringLiteral("ipv4.method"), QStringLiteral("disabled"), QStringLiteral("ipv6.method"), QStringLiteral("disabled")});
}

Cmd::Result NmCfg::addBridge(const QString &name, bool stp)
{
    return add({QStringLiteral("type"), QStringLiteral("bridge"), QStringLiteral("con-name"), name, QStringLiteral("ifname"), name,
                QStringLiteral("bridge.stp"), stp ? QStringLiteral("yes") : QStringLiteral("no"),
                QStringLiteral("ipv4.method"), QStringLiteral("disabled"), QStringLiteral("ipv6.method"), QStringLiteral("disabled")});
}

Cmd::Result NmCfg::addBond(const QString &name, const QString &mode)
{
    return add({QStringLiteral("type"), QStringLiteral("bond"), QStringLiteral("con-name"), name, QStringLiteral("ifname"), name,
                QStringLiteral("bond.options"), QStringLiteral("mode=%1").arg(mode),
                QStringLiteral("ipv4.method"), QStringLiteral("disabled"), QStringLiteral("ipv6.method"), QStringLiteral("disabled")});
}

Cmd::Result NmCfg::addPort(const QString &master, const QString &masterType, const QString &iface)
{
    return add({QStringLiteral("type"), QStringLiteral("ethernet"), QStringLiteral("con-name"), QStringLiteral("%1-port-%2").arg(master, iface),
                QStringLiteral("ifname"), iface, QStringLiteral("master"), master, QStringLiteral("slave-type"), masterType});
}

Cmd::Result NmCfg::addDummy(const QString &name)
{
    return add({QStringLiteral("type"), QStringLiteral("dummy"), QStringLiteral("con-name"), name, QStringLiteral("ifname"), name,
                QStringLiteral("ipv4.method"), QStringLiteral("disabled"), QStringLiteral("ipv6.method"), QStringLiteral("disabled")});
}

Cmd::Result NmCfg::addWireGuard(const QString &name, const QString &privateKey, int listenPort, const QString &address)
{
    QStringList a{QStringLiteral("type"), QStringLiteral("wireguard"), QStringLiteral("con-name"), name, QStringLiteral("ifname"), name};
    if (!privateKey.isEmpty())
        a << QStringLiteral("wireguard.private-key") << privateKey;
    if (listenPort > 0)
        a << QStringLiteral("wireguard.listen-port") << QString::number(listenPort);
    if (!address.isEmpty())
        a << QStringLiteral("ipv4.method") << QStringLiteral("manual") << QStringLiteral("ipv4.addresses") << address;
    else
        a << QStringLiteral("ipv4.method") << QStringLiteral("disabled");
    a << QStringLiteral("ipv6.method") << QStringLiteral("disabled");
    return add(a);
}

Cmd::Result NmCfg::changeList(const Connection &c, const QString &property, const QString &value, bool addIt)
{
    QStringList pv;
    // A static address on a profile that has none: it becomes "manual",
    // unless it takes DHCP (a second, static address next to the lease).
    if (addIt && property.endsWith(QLatin1String(".addresses"))) {
        const QString method = property.startsWith(QLatin1String("ipv6")) ? c.ipv6Method : c.ipv4Method;
        if (method == QLatin1String("disabled") || method == QLatin1String("link-local") || method == QLatin1String("ignore"))
            pv << property.section(u'.', 0, 0) + QStringLiteral(".method") << QStringLiteral("manual");
    }
    pv << (addIt ? u'+' : u'-') + property << value;
    return modify(c.uuid, pv);
}

QMap<QString, QString> NmCfg::dhcpLease(const QString &device)
{
    QMap<QString, QString> out;
    const Cmd::Result r = Cmd::read("nmcli", {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DHCP4"), QStringLiteral("device"),
                                              QStringLiteral("show"), device});
    for (const QString &line : QString::fromUtf8(r.out).split(u'\n', Qt::SkipEmptyParts)) {
        // DHCP4.OPTION[3]:dhcp_lease_time = 86400
        const QString value = line.section(u':', 1);
        const int eq = int(value.indexOf(QStringLiteral(" = ")));
        if (eq > 0)
            out.insert(value.left(eq).trimmed(), value.mid(eq + 3).trimmed());
    }
    return out;
}
