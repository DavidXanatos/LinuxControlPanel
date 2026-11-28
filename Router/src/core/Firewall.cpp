#include "core/Firewall.h"

#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

const char *const kAuto = "lcp-auto: ";

struct BaseChain
{
    Nft::Section section;
    const char *name;     // WinBox's
    const char *nftName;
    const char *type;
    const char *hook;
    const char *priority;
};

const QList<BaseChain> &baseChains()
{
    static const QList<BaseChain> list{
        {Nft::Section::Raw, "prerouting", "raw_prerouting", "filter", "prerouting", "raw"},
        {Nft::Section::Raw, "output", "raw_output", "filter", "output", "raw"},
        {Nft::Section::Mangle, "prerouting", "mangle_prerouting", "filter", "prerouting", "mangle"},
        {Nft::Section::Mangle, "input", "mangle_input", "filter", "input", "mangle"},
        {Nft::Section::Mangle, "forward", "mangle_forward", "filter", "forward", "mangle"},
        {Nft::Section::Mangle, "output", "mangle_output", "route", "output", "mangle"},
        {Nft::Section::Mangle, "postrouting", "mangle_postrouting", "filter", "postrouting", "mangle"},
        {Nft::Section::Nat, "dstnat", "dstnat", "nat", "prerouting", "dstnat"},
        {Nft::Section::Nat, "srcnat", "srcnat", "nat", "postrouting", "srcnat"},
        {Nft::Section::Nat, "output", "nat_output", "nat", "output", "-100"},
        {Nft::Section::Filter, "input", "input", "filter", "input", "filter"},
        {Nft::Section::Filter, "forward", "forward", "filter", "forward", "filter"},
        {Nft::Section::Filter, "output", "output", "filter", "output", "filter"},
    };
    return list;
}

QJsonArray toArray(const QList<QPair<QString, QString>> &pairs)
{
    QJsonArray a;
    for (const auto &[f, t] : pairs)
        a << QJsonObject{{QStringLiteral("family"), f}, {QStringLiteral("table"), t}};
    return a;
}

QString autoRule(const QString &text, const QString &what)
{
    return QStringLiteral("%1 comment %2").arg(text, nftQuote(QLatin1String(kAuto) + what));
}

} // namespace

QList<Firewall::OwnRule> Firewall::Config::rulesOf(Nft::Section s) const
{
    QList<OwnRule> out;
    for (const OwnRule &r : rules)
        if (r.section == s)
            out << r;
    return out;
}

const Firewall::AddressList *Firewall::Config::list(const QString &name) const
{
    for (const AddressList &l : lists)
        if (l.name == name)
            return &l;
    return nullptr;
}

QStringList Firewall::chainsOf(Nft::Section s)
{
    QStringList out;
    for (const BaseChain &b : baseChains())
        if (b.section == s)
            out << QLatin1String(b.name);
    return out;
}

QString Firewall::nftChain(Nft::Section s, const QString &chain)
{
    for (const BaseChain &b : baseChains())
        if (b.section == s && chain == QLatin1String(b.name))
            return QLatin1String(b.nftName);
    // A chain of the user's own: named after its section, except in Filter.
    switch (s) {
    case Nft::Section::Mangle: return QStringLiteral("mangle_") + chain;
    case Nft::Section::Raw: return QStringLiteral("raw_") + chain;
    case Nft::Section::Nat: return QStringLiteral("nat_") + chain;
    case Nft::Section::Filter: break;
    }
    return chain;
}

QString Firewall::sectionKey(Nft::Section s)
{
    switch (s) {
    case Nft::Section::Filter: return QStringLiteral("filter");
    case Nft::Section::Nat: return QStringLiteral("nat");
    case Nft::Section::Mangle: return QStringLiteral("mangle");
    case Nft::Section::Raw: return QStringLiteral("raw");
    }
    return QString();
}

Nft::Section Firewall::sectionFromKey(const QString &key)
{
    if (key == QLatin1String("nat"))
        return Nft::Section::Nat;
    if (key == QLatin1String("mangle"))
        return Nft::Section::Mangle;
    if (key == QLatin1String("raw"))
        return Nft::Section::Raw;
    return Nft::Section::Filter;
}

QString Firewall::configFile()
{
    return Cmd::configDir() + QStringLiteral("/firewall.json");
}

QString Firewall::scriptFile()
{
    return Cmd::configDir() + QStringLiteral("/firewall.nft");
}

QString Firewall::unitName()
{
    return QStringLiteral("linuxcp-firewall.service");
}

Firewall::Config Firewall::load()
{
    Config c;
    const QJsonObject o = QJsonDocument::fromJson(Cmd::readFile(configFile())).object();
    c.enabled = o.value(QStringLiteral("enabled")).toBool();
    c.blockIncoming = o.value(QStringLiteral("blockIncoming")).toBool();
    c.blockForward = o.value(QStringLiteral("blockForward")).toBool();
    c.blockOutgoing = o.value(QStringLiteral("blockOutgoing")).toBool();
    c.allowPing = o.value(QStringLiteral("allowPing")).toBool(true);
    for (const QJsonValue &v : o.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject ro = v.toObject();
        OwnRule r;
        r.section = sectionFromKey(ro.value(QStringLiteral("section")).toString());
        r.rule = Rule::fromJson(ro);
        c.rules << r;
    }
    for (const QJsonValue &v : o.value(QStringLiteral("lists")).toArray()) {
        const QJsonObject lo = v.toObject();
        AddressList l;
        l.name = lo.value(QStringLiteral("name")).toString();
        l.family = lo.value(QStringLiteral("family")).toString(QStringLiteral("ipv4"));
        l.timeouts = lo.value(QStringLiteral("timeouts")).toBool();
        for (const QJsonValue &e : lo.value(QStringLiteral("entries")).toArray()) {
            const QJsonObject eo = e.toObject();
            l.entries << ListEntry{eo.value(QStringLiteral("address")).toString(), eo.value(QStringLiteral("timeout")).toString(),
                                   eo.value(QStringLiteral("comment")).toString()};
        }
        c.lists << l;
    }
    for (const QJsonValue &v : o.value(QStringLiteral("adopted")).toArray())
        c.adopted << qMakePair(v.toObject().value(QStringLiteral("family")).toString(), v.toObject().value(QStringLiteral("table")).toString());
    return c;
}

bool Firewall::save(const Config &c, QString *error)
{
    QJsonObject o;
    o.insert(QStringLiteral("enabled"), c.enabled);
    o.insert(QStringLiteral("blockIncoming"), c.blockIncoming);
    o.insert(QStringLiteral("blockForward"), c.blockForward);
    o.insert(QStringLiteral("blockOutgoing"), c.blockOutgoing);
    o.insert(QStringLiteral("allowPing"), c.allowPing);
    QJsonArray rules;
    for (const OwnRule &r : c.rules) {
        QJsonObject ro = r.rule.toJson();
        ro.insert(QStringLiteral("section"), sectionKey(r.section));
        rules << ro;
    }
    o.insert(QStringLiteral("rules"), rules);
    QJsonArray lists;
    for (const AddressList &l : c.lists) {
        QJsonArray entries;
        for (const ListEntry &e : l.entries) {
            QJsonObject eo{{QStringLiteral("address"), e.address}};
            if (!e.timeout.isEmpty())
                eo.insert(QStringLiteral("timeout"), e.timeout);
            if (!e.comment.isEmpty())
                eo.insert(QStringLiteral("comment"), e.comment);
            entries << eo;
        }
        lists << QJsonObject{{QStringLiteral("name"), l.name}, {QStringLiteral("family"), l.family},
                             {QStringLiteral("timeouts"), l.timeouts}, {QStringLiteral("entries"), entries}};
    }
    o.insert(QStringLiteral("lists"), lists);
    o.insert(QStringLiteral("adopted"), toArray(c.adopted));
    return Cmd::writeFile(configFile(), QJsonDocument(o).toJson(QJsonDocument::Indented), error, 0600);
}

bool Firewall::isAutoRule(const Rule &r)
{
    return r.comment.startsWith(QLatin1String(kAuto));
}

QString Firewall::script(const Config &c)
{
    const auto setFamily = [&c](const QString &name) {
        const AddressList *l = c.list(name);
        return l ? l->family : QStringLiteral("ipv4");
    };
    QStringList body;
    for (const AddressList &l : c.lists) {
        QStringList entries;
        for (const ListEntry &e : l.entries) {
            QString el = e.address;
            if (!e.timeout.isEmpty() && l.timeouts)
                el += QStringLiteral(" timeout %1").arg(e.timeout);
            if (!e.comment.isEmpty())
                el += QStringLiteral(" comment %1").arg(nftQuote(e.comment));
            entries << el;
        }
        body << QStringLiteral("\tset %1 {\n\t\ttype %2\n\t\tflags interval%3\n%4\t}")
                    .arg(Nft::quoteName(l.name), l.family == QLatin1String("ipv6") ? QStringLiteral("ipv6_addr") : QStringLiteral("ipv4_addr"),
                         l.timeouts ? QStringLiteral(", timeout") : QString(),
                         entries.isEmpty() ? QString()
                                           : QStringLiteral("\t\tauto-merge\n\t\telements = { %1 }\n").arg(entries.join(QStringLiteral(", "))));
    }

    // Each chain that has something in it: base chains with their hook,
    // the user's own chains plain.
    struct ChainText
    {
        QString header;
        QStringList rules;
    };
    QList<QPair<QString, ChainText>> chains;
    const auto chainFor = [&](Nft::Section s, const QString &name) -> ChainText & {
        const QString nftName = nftChain(s, name);
        for (auto &p : chains)
            if (p.first == nftName)
                return p.second;
        ChainText t;
        for (const BaseChain &b : baseChains()) {
            if (b.section == s && name == QLatin1String(b.name)) {
                QString policy = QStringLiteral("accept");
                if (s == Nft::Section::Filter) {
                    if ((name == QLatin1String("input") && c.blockIncoming) || (name == QLatin1String("forward") && c.blockForward)
                        || (name == QLatin1String("output") && c.blockOutgoing))
                        policy = QStringLiteral("drop");
                }
                t.header = QStringLiteral("type %1 hook %2 priority %3; policy %4;")
                               .arg(QLatin1String(b.type), QLatin1String(b.hook), QLatin1String(b.priority), policy);
            }
        }
        chains << qMakePair(nftName, t);
        return chains.last().second;
    };

    // The defaults Windows' firewall has when it blocks: what was allowed
    // out may come back, the machine may talk to itself, broken packets go.
    const auto protect = [&](const QString &chain, bool loopback) {
        ChainText &t = chainFor(Nft::Section::Filter, chain);
        t.rules << autoRule(QStringLiteral("ct state established,related accept"), QStringLiteral("replies to allowed connections"));
        t.rules << autoRule(QStringLiteral("ct state invalid drop"), QStringLiteral("broken packets"));
        if (loopback)
            t.rules << autoRule(chain == QLatin1String("output") ? QStringLiteral("oifname \"lo\" accept") : QStringLiteral("iifname \"lo\" accept"),
                                QStringLiteral("this machine to itself"));
        if (c.allowPing) {
            t.rules << autoRule(QStringLiteral("meta l4proto icmp icmp type { echo-request, destination-unreachable, time-exceeded } accept"),
                                QStringLiteral("ping and ICMP errors"));
            // IPv6 does not work without neighbour discovery.
            t.rules << autoRule(QStringLiteral("meta l4proto ipv6-icmp accept"), QStringLiteral("ICMPv6, neighbour discovery"));
        }
    };
    if (c.blockIncoming)
        protect(QStringLiteral("input"), true);
    if (c.blockForward)
        protect(QStringLiteral("forward"), false);
    if (c.blockOutgoing)
        protect(QStringLiteral("output"), true);

    for (const OwnRule &r : c.rules) {
        if (r.rule.chain.isEmpty())
            continue;
        ChainText &t = chainFor(r.section, r.rule.chain);
        // A jump goes to a chain in the same section.
        Rule rule = r.rule;
        if ((rule.action == QLatin1String("jump") || rule.action == QLatin1String("goto")) && !rule.actionArg.isEmpty()) {
            rule.actionArg = Nft::quoteName(nftChain(r.section, rule.actionArg));
            chainFor(r.section, r.rule.actionArg);
        }
        if (!r.rule.disabled)
            t.rules << rule.toText(QStringLiteral("inet"), setFamily);
    }

    for (const auto &[name, t] : chains) {
        QString chain = QStringLiteral("\tchain %1 {\n").arg(Nft::quoteName(name));
        if (!t.header.isEmpty())
            chain += QStringLiteral("\t\t%1\n").arg(t.header);
        for (const QString &r : t.rules)
            chain += QStringLiteral("\t\t%1\n").arg(r);
        chain += QStringLiteral("\t}");
        body << chain;
    }

    return QStringLiteral("# LinuxCP Router: its firewall table. Written by the Router tool;\n"
                          "# changes made here are overwritten.\n"
                          "table inet linuxcp\n"
                          "delete table inet linuxcp\n"
                          "table inet linuxcp {\n%1\n}\n")
        .arg(body.join(u'\n'));
}

bool Firewall::apply(const Config &c, bool persistToo, QString *error)
{
    if (c.enabled) {
        const QString s = script(c);
        const Cmd::Result check = Nft::run(s, true);
        if (!check.ok()) {
            if (error)
                *error = check.message();
            return false;
        }
        const Cmd::Result r = Nft::run(s);
        if (!r.ok()) {
            if (error)
                *error = r.message();
            return false;
        }
    } else {
        Nft::Ruleset rs = Nft::load();
        if (rs.table(QStringLiteral("inet"), QStringLiteral("linuxcp"))) {
            const Cmd::Result r = Nft::deleteTable(QStringLiteral("inet"), QStringLiteral("linuxcp"));
            if (!r.ok()) {
                if (error)
                    *error = r.message();
                return false;
            }
        }
    }
    return !persistToo || persist(c, error);
}

bool Firewall::persist(const Config &c, QString *error)
{
    if (!save(c, error))
        return false;
    QString boot = c.enabled ? script(c) : QStringLiteral("# LinuxCP Router: its firewall is switched off.\n");
    for (const auto &[family, table] : c.adopted) {
        const QByteArray dump = Nft::dumpTable(family, table);
        if (dump.isEmpty())
            continue;
        boot += QStringLiteral("\n# Taken over from %1 %2: as it was when last saved.\ntable %1 %2\ndelete table %1 %2\n%3")
                    .arg(family, Nft::quoteName(table), QString::fromUtf8(dump));
    }
    if (!Cmd::writeFile(scriptFile(), boot.toUtf8(), error, 0600))
        return false;

    const bool wanted = c.enabled || !c.adopted.isEmpty();
    const QString unit = Cmd::unitDir() + u'/' + unitName();
    if (wanted && !QFileInfo::exists(unit)) {
        const QString text = QStringLiteral(
            "# Written by the LinuxCP Router tool: loads its firewall at boot.\n"
            "[Unit]\n"
            "Description=LinuxCP firewall (the Router tool's nftables rules)\n"
            "Documentation=file:%1\n"
            "Wants=network-pre.target\n"
            "Before=network-pre.target shutdown.target\n"
            "After=nftables.service\n"
            "Conflicts=shutdown.target\n"
            "DefaultDependencies=no\n\n"
            "[Service]\n"
            "Type=oneshot\n"
            "RemainAfterExit=yes\n"
            "ExecStart=%2 -f %1\n\n"
            "[Install]\n"
            "WantedBy=sysinit.target\n")
                                 .arg(scriptFile(), Cmd::tool("nft").isEmpty() ? QStringLiteral("/usr/sbin/nft") : Cmd::tool("nft"));
        if (!Cmd::writeFile(unit, text.toUtf8(), error))
            return false;
        Cmd::change("systemctl", {QStringLiteral("daemon-reload")});
    }
    if (wanted || bootEnabled()) {
        const Cmd::Result r = Cmd::change("systemctl", {wanted ? QStringLiteral("enable") : QStringLiteral("disable"), unitName()});
        if (!r.ok()) {
            if (error)
                *error = r.message();
            return false;
        }
    }
    return true;
}

void Firewall::takeCounters(Config &c, const Nft::Ruleset &rs)
{
    const Nft::Table *t = rs.table(QStringLiteral("inet"), QStringLiteral("linuxcp"));
    QHash<QString, int> next; // nft chain -> next live rule index
    for (OwnRule &r : c.rules) {
        r.rule.packets = r.rule.bytes = 0;
        if (!t || r.rule.disabled)
            continue;
        const QString name = nftChain(r.section, r.rule.chain);
        for (const Nft::Chain &ch : t->chains) {
            if (ch.name != name)
                continue;
            int &i = next[name];
            while (i < ch.rules.size() && isAutoRule(ch.rules.at(i).rule))
                ++i;
            if (i < ch.rules.size()) {
                r.rule.packets = ch.rules.at(i).rule.packets;
                r.rule.bytes = ch.rules.at(i).rule.bytes;
                ++i;
            }
        }
    }
}

bool Firewall::bootEnabled()
{
    if (Cmd::testMode())
        return QFileInfo::exists(Cmd::unitDir() + u'/' + unitName());
    return Cmd::read("systemctl", {QStringLiteral("is-enabled"), unitName()}).ok();
}
