#include "core/Nft.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

QString elementValue(const QJsonValue &v)
{
    if (v.isString())
        return v.toString();
    if (v.isDouble())
        return QString::number(v.toInteger());
    const QJsonObject o = v.toObject();
    if (o.contains(QStringLiteral("prefix"))) {
        const QJsonObject p = o.value(QStringLiteral("prefix")).toObject();
        return QStringLiteral("%1/%2").arg(elementValue(p.value(QStringLiteral("addr"))))
            .arg(p.value(QStringLiteral("len")).toInt());
    }
    if (o.contains(QStringLiteral("range"))) {
        const QJsonArray r = o.value(QStringLiteral("range")).toArray();
        return QStringLiteral("%1-%2").arg(elementValue(r.at(0)), elementValue(r.at(1)));
    }
    if (o.contains(QStringLiteral("concat"))) {
        QStringList parts;
        for (const QJsonValue &p : o.value(QStringLiteral("concat")).toArray())
            parts << elementValue(p);
        return parts.join(QStringLiteral(" . "));
    }
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString duration(qint64 seconds)
{
    if (seconds <= 0)
        return QString();
    QString s;
    if (seconds >= 86400) {
        s += QStringLiteral("%1d").arg(seconds / 86400);
        seconds %= 86400;
    }
    if (seconds >= 3600) {
        s += QStringLiteral("%1h").arg(seconds / 3600);
        seconds %= 3600;
    }
    if (seconds >= 60) {
        s += QStringLiteral("%1m").arg(seconds / 60);
        seconds %= 60;
    }
    if (seconds)
        s += QStringLiteral("%1s").arg(seconds);
    return s;
}

Nft::Section classify(const QString &type, const QString &hook, int prio, bool base)
{
    if (!base)
        return Nft::Section::Filter;
    if (type == QLatin1String("nat"))
        return Nft::Section::Nat;
    if (type == QLatin1String("route"))
        return Nft::Section::Mangle;
    if (prio <= -250)
        return Nft::Section::Raw;
    if (prio < -50 || ((hook == QLatin1String("prerouting") || hook == QLatin1String("postrouting")) && prio < 0))
        return Nft::Section::Mangle;
    return Nft::Section::Filter;
}

/// Rule texts from "nft -a list ruleset": "family table chain" -> handle -> text.
QHash<QString, QList<QPair<qint64, QString>>> ruleTexts(const QByteArray &listing)
{
    QHash<QString, QList<QPair<qint64, QString>>> out;
    static const QRegularExpression tableRe(QStringLiteral("^table (\\S+) (\\S+) \\{"));
    static const QRegularExpression chainRe(QStringLiteral("^chain (\\S+) \\{"));
    static const QRegularExpression handleRe(QStringLiteral("\\s*# handle (\\d+)\\s*$"));
    QString family, table, chain;
    int depth = 0;
    bool inChain = false;
    for (const QByteArray &raw : listing.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty())
            continue;
        const QRegularExpressionMatch hm = handleRe.match(line);
        QString body = hm.hasMatch() ? line.left(hm.capturedStart()) : line;
        if (depth == 0) {
            const QRegularExpressionMatch m = tableRe.match(body);
            if (m.hasMatch()) {
                family = m.captured(1);
                table = m.captured(2);
                depth = 1;
            }
            continue;
        }
        if (body == QLatin1String("}")) {
            if (depth == 2)
                inChain = false;
            --depth;
            continue;
        }
        if (depth == 1) {
            const QRegularExpressionMatch m = chainRe.match(body);
            if (m.hasMatch()) {
                chain = m.captured(1);
                if (chain.startsWith(u'"'))
                    chain = chain.mid(1, chain.size() - 2);
                inChain = true;
            }
            if (body.endsWith(u'{'))
                ++depth;
            continue;
        }
        if (body.endsWith(u'{')) {
            ++depth;
            continue;
        }
        if (depth == 2 && inChain && hm.hasMatch() && !body.startsWith(QLatin1String("type ")))
            out[family + u' ' + table + u' ' + chain] << qMakePair(hm.captured(1).toLongLong(), body.trimmed());
    }
    return out;
}

} // namespace

QString Nft::sectionName(Section s)
{
    switch (s) {
    case Section::Filter: return QStringLiteral("Filter");
    case Section::Nat: return QStringLiteral("NAT");
    case Section::Mangle: return QStringLiteral("Mangle");
    case Section::Raw: return QStringLiteral("Raw");
    }
    return QString();
}

QString Nft::Set::addressFamily() const
{
    if (type.startsWith(QLatin1String("ipv4_addr")))
        return QStringLiteral("ipv4");
    if (type.startsWith(QLatin1String("ipv6_addr")))
        return QStringLiteral("ipv6");
    return QString();
}

QString Nft::Table::owner() const
{
    if (ours())
        return QStringLiteral("LinuxCP");
    if (name.startsWith(QLatin1String("nm-")))
        return QStringLiteral("NetworkManager");
    if (name == QLatin1String("firewalld"))
        return QStringLiteral("firewalld");
    if (name.startsWith(QLatin1String("libvirt")))
        return QStringLiteral("libvirt");
    if (name == QLatin1String("docker") || name.startsWith(QLatin1String("docker")))
        return QStringLiteral("Docker");
    if ((family == QLatin1String("ip") || family == QLatin1String("ip6"))
        && (name == QLatin1String("filter") || name == QLatin1String("nat") || name == QLatin1String("mangle")
            || name == QLatin1String("raw") || name == QLatin1String("security")))
        return QStringLiteral("iptables-nft");
    return QStringLiteral("nftables");
}

const Nft::Set *Nft::Table::set(const QString &setName) const
{
    for (const Set &s : sets)
        if (s.name == setName)
            return &s;
    return nullptr;
}

const Nft::Table *Nft::Ruleset::table(const QString &family, const QString &name) const
{
    for (const Table &t : tables)
        if (t.family == family && t.name == name)
            return &t;
    return nullptr;
}

Nft::Ruleset Nft::load()
{
    Ruleset rs;
    if (!Cmd::has("nft")) {
        rs.error = QStringLiteral("nft (nftables) is not installed.");
        return rs;
    }
    const Cmd::Result j = Cmd::read("nft", {QStringLiteral("-j"), QStringLiteral("list"), QStringLiteral("ruleset")});
    if (!j.ok()) {
        rs.error = j.message();
        return rs;
    }
    const Cmd::Result a = Cmd::read("nft", {QStringLiteral("-a"), QStringLiteral("list"), QStringLiteral("ruleset")});
    const auto texts = ruleTexts(a.out);

    const QJsonArray items = QJsonDocument::fromJson(j.out).object().value(QStringLiteral("nftables")).toArray();
    QHash<QString, int> tableIndex;
    const auto tableOf = [&](const QJsonObject &o) -> Table * {
        const QString key = o.value(QStringLiteral("family")).toString() + u' ' + o.value(QStringLiteral("table")).toString();
        const auto it = tableIndex.constFind(key);
        return it == tableIndex.constEnd() ? nullptr : &rs.tables[*it];
    };
    for (const QJsonValue &v : items) {
        const QJsonObject item = v.toObject();
        if (item.contains(QStringLiteral("table"))) {
            const QJsonObject o = item.value(QStringLiteral("table")).toObject();
            Table t;
            t.family = o.value(QStringLiteral("family")).toString();
            t.name = o.value(QStringLiteral("name")).toString();
            t.handle = o.value(QStringLiteral("handle")).toInteger();
            tableIndex.insert(t.family + u' ' + t.name, int(rs.tables.size()));
            rs.tables << t;
        } else if (item.contains(QStringLiteral("chain"))) {
            const QJsonObject o = item.value(QStringLiteral("chain")).toObject();
            Table *t = tableOf(o);
            if (!t)
                continue;
            Chain c;
            c.family = t->family;
            c.table = t->name;
            c.name = o.value(QStringLiteral("name")).toString();
            c.handle = o.value(QStringLiteral("handle")).toInteger();
            c.base = o.contains(QStringLiteral("hook"));
            c.type = o.value(QStringLiteral("type")).toString();
            c.hook = o.value(QStringLiteral("hook")).toString();
            c.priority = o.value(QStringLiteral("prio")).toInt();
            c.policy = o.value(QStringLiteral("policy")).toString();
            c.section = classify(c.type, c.hook, c.priority, c.base);
            for (const auto &[handle, text] : texts.value(c.family + u' ' + c.table + u' ' + c.name)) {
                RuleRef r;
                r.handle = handle;
                r.text = text;
                r.rule = Rule::parse(text);
                r.rule.chain = c.name;
                c.rules << r;
            }
            t->chains << c;
        } else if (item.contains(QStringLiteral("set")) || item.contains(QStringLiteral("map"))) {
            const bool map = item.contains(QStringLiteral("map"));
            const QJsonObject o = item.value(map ? QStringLiteral("map") : QStringLiteral("set")).toObject();
            Table *t = tableOf(o);
            if (!t)
                continue;
            Set s;
            s.family = t->family;
            s.table = t->name;
            s.name = o.value(QStringLiteral("name")).toString();
            s.handle = o.value(QStringLiteral("handle")).toInteger();
            s.map = map;
            const QJsonValue type = o.value(QStringLiteral("type"));
            if (type.isArray()) {
                QStringList parts;
                for (const QJsonValue &p : type.toArray())
                    parts << p.toString();
                s.type = parts.join(QStringLiteral(" . "));
            } else {
                s.type = type.toString();
            }
            for (const QJsonValue &f : o.value(QStringLiteral("flags")).toArray())
                s.flags << f.toString();
            if (o.value(QStringLiteral("flags")).isString())
                s.flags << o.value(QStringLiteral("flags")).toString();
            s.timeout = duration(o.value(QStringLiteral("timeout")).toInteger());
            for (const QJsonValue &e : o.value(QStringLiteral("elem")).toArray()) {
                Element el;
                QJsonValue val = e;
                if (map && e.isArray())
                    val = e.toArray().at(0);
                const QJsonObject eo = val.toObject();
                if (eo.contains(QStringLiteral("elem"))) {
                    const QJsonObject inner = eo.value(QStringLiteral("elem")).toObject();
                    el.value = elementValue(inner.value(QStringLiteral("val")));
                    el.timeout = duration(inner.value(QStringLiteral("timeout")).toInteger());
                    el.expires = duration(inner.value(QStringLiteral("expires")).toInteger());
                    el.comment = inner.value(QStringLiteral("comment")).toString();
                } else {
                    el.value = elementValue(val);
                }
                s.elements << el;
            }
            t->sets << s;
        }
    }
    return rs;
}

QByteArray Nft::dump()
{
    return Cmd::read("nft", {QStringLiteral("list"), QStringLiteral("ruleset")}).out;
}

QByteArray Nft::dumpTable(const QString &family, const QString &name)
{
    return Cmd::read("nft", {QStringLiteral("list"), QStringLiteral("table"), family, name}).out;
}

Cmd::Result Nft::run(const QString &script, bool check)
{
    QStringList args;
    if (check)
        args << QStringLiteral("-c");
    args << QStringLiteral("-f") << QStringLiteral("-");
    const QByteArray in = script.toUtf8() + (script.endsWith(u'\n') ? "" : "\n");
    return check ? Cmd::read("nft", args, in) : Cmd::change("nft", args, in);
}

QString Nft::quoteName(const QString &name)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
    return plain.match(name).hasMatch() ? name : nftQuote(name);
}

QString Nft::chainSpec(const Chain &c)
{
    return QStringLiteral("%1 %2 %3").arg(c.family, quoteName(c.table), quoteName(c.name));
}

Cmd::Result Nft::replaceRule(const Chain &c, qint64 handle, const QString &text)
{
    return run(QStringLiteral("replace rule %1 handle %2 %3").arg(chainSpec(c)).arg(handle).arg(text));
}

Cmd::Result Nft::deleteRule(const Chain &c, qint64 handle)
{
    return run(QStringLiteral("delete rule %1 handle %2").arg(chainSpec(c)).arg(handle));
}

Cmd::Result Nft::insertRule(const Chain &c, const QString &text, qint64 beforeHandle)
{
    if (beforeHandle > 0)
        return run(QStringLiteral("insert rule %1 position %2 %3").arg(chainSpec(c)).arg(beforeHandle).arg(text));
    return run(QStringLiteral("add rule %1 %2").arg(chainSpec(c), text));
}

Cmd::Result Nft::setPolicy(const Chain &c, const QString &policy)
{
    return run(QStringLiteral("chain %1 { policy %2 ; }").arg(chainSpec(c), policy));
}

Cmd::Result Nft::resetCounters(const QString &family, const QString &table)
{
    return run(QStringLiteral("reset rules %1 %2").arg(family, quoteName(table)));
}

Cmd::Result Nft::deleteTable(const QString &family, const QString &table)
{
    return run(QStringLiteral("delete table %1 %2").arg(family, quoteName(table)));
}

Cmd::Result Nft::addElement(const Set &s, const Element &e)
{
    QString el = e.value;
    if (!e.timeout.isEmpty())
        el += QStringLiteral(" timeout %1").arg(e.timeout);
    if (!e.comment.isEmpty())
        el += QStringLiteral(" comment %1").arg(nftQuote(e.comment));
    return run(QStringLiteral("add element %1 %2 %3 { %4 }").arg(s.family, quoteName(s.table), quoteName(s.name), el));
}

Cmd::Result Nft::deleteElement(const Set &s, const QString &value)
{
    return run(QStringLiteral("delete element %1 %2 %3 { %4 }").arg(s.family, quoteName(s.table), quoteName(s.name), value));
}

Cmd::Result Nft::addSet(const QString &family, const QString &table, const QString &name, const QString &type, bool interval, bool timeout)
{
    QStringList flags;
    if (interval)
        flags << QStringLiteral("interval");
    if (timeout)
        flags << QStringLiteral("timeout");
    return run(QStringLiteral("add set %1 %2 %3 { type %4 ;%5 }")
                   .arg(family, quoteName(table), quoteName(name), type,
                        flags.isEmpty() ? QString() : QStringLiteral(" flags %1 ;").arg(flags.join(QStringLiteral(", ")))));
}

Cmd::Result Nft::deleteSet(const Set &s)
{
    return run(QStringLiteral("delete set %1 %2 %3").arg(s.family, quoteName(s.table), quoteName(s.name)));
}

QString Nft::legacyIptables()
{
    QString out;
    for (const char *t : {"iptables-legacy-save", "ip6tables-legacy-save"}) {
        if (!Cmd::has(t))
            continue;
        const QString text = QString::fromUtf8(Cmd::read(t, {}).out);
        // Only tables with rules in them, not the empty default chains.
        bool rules = false;
        for (const QString &line : text.split(u'\n'))
            rules |= line.startsWith(QLatin1String("-A "));
        if (rules)
            out += QStringLiteral("# %1\n%2\n").arg(QLatin1String(t), text);
    }
    return out;
}
