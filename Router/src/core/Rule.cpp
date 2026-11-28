#include "core/Rule.h"

#include <QSet>

namespace {

// ---------------------------------------------------------------- lexer

/// nft rule text in tokens: words, "quoted strings" (kept with their quotes),
/// { sets } (kept whole), and "!=".
QStringList tokenize(const QString &text)
{
    QStringList out;
    int i = 0;
    const int n = int(text.size());
    while (i < n) {
        const QChar c = text.at(i);
        if (c.isSpace()) {
            ++i;
            continue;
        }
        if (c == u'"') {
            int j = i + 1;
            while (j < n && text.at(j) != u'"') {
                if (text.at(j) == u'\\')
                    ++j;
                ++j;
            }
            out << text.mid(i, j - i + 1);
            i = j + 1;
            continue;
        }
        if (c == u'{') {
            int depth = 0, j = i;
            bool quoted = false;
            for (; j < n; ++j) {
                const QChar d = text.at(j);
                if (d == u'"')
                    quoted = !quoted;
                if (quoted)
                    continue;
                if (d == u'{')
                    ++depth;
                else if (d == u'}' && --depth == 0)
                    break;
            }
            out << text.mid(i, j - i + 1);
            i = j + 1;
            continue;
        }
        int j = i;
        while (j < n && !text.at(j).isSpace() && text.at(j) != u'{' && text.at(j) != u'"')
            ++j;
        out << text.mid(i, j - i);
        i = j;
    }
    return out;
}

QString unquote(const QString &t)
{
    if (t.size() >= 2 && t.startsWith(u'"') && t.endsWith(u'"')) {
        QString s = t.mid(1, t.size() - 2);
        s.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        s.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        return s;
    }
    return t;
}

/// "{ 80, 443 }" -> "80,443"; "{ "a", "b" }" -> "a,b"; "eth0" -> "eth0".
QString valueOf(const QString &t)
{
    if (t.startsWith(u'{')) {
        QStringList items;
        const QString inner = t.mid(1, t.size() - 2);
        for (const QString &part : inner.split(u',', Qt::SkipEmptyParts))
            items << unquote(part.trimmed());
        return items.join(u',');
    }
    return unquote(t);
}

const QSet<QString> &starters()
{
    static const QSet<QString> s{
        QStringLiteral("iifname"), QStringLiteral("iif"),       QStringLiteral("oifname"),  QStringLiteral("oif"),
        QStringLiteral("ip"),      QStringLiteral("ip6"),       QStringLiteral("meta"),     QStringLiteral("tcp"),
        QStringLiteral("udp"),     QStringLiteral("sctp"),      QStringLiteral("th"),       QStringLiteral("udplite"),
        QStringLiteral("ct"),      QStringLiteral("counter"),   QStringLiteral("log"),      QStringLiteral("limit"),
        QStringLiteral("accept"),  QStringLiteral("drop"),      QStringLiteral("reject"),   QStringLiteral("jump"),
        QStringLiteral("goto"),    QStringLiteral("return"),    QStringLiteral("masquerade"), QStringLiteral("snat"),
        QStringLiteral("dnat"),    QStringLiteral("redirect"),  QStringLiteral("notrack"),  QStringLiteral("comment"),
        QStringLiteral("icmp"),    QStringLiteral("icmpv6"),    QStringLiteral("mark"),     QStringLiteral("queue"),
        QStringLiteral("continue"),
    };
    return s;
}

QString neg(bool negated, const QString &v)
{
    return negated ? u'!' + v : v;
}

// --------------------------------------------------------------- writer

/// "!80,443" -> "!= { 80, 443 }"; "eth0" with quote -> "\"eth0\"".
QString setOrValue(const QString &value, bool quote)
{
    QString v = value.trimmed();
    QString op;
    if (v.startsWith(u'!')) {
        op = QStringLiteral("!= ");
        v = v.mid(1).trimmed();
    }
    QStringList items;
    for (const QString &part : v.split(u',', Qt::SkipEmptyParts))
        items << (quote ? nftQuote(part.trimmed()) : part.trimmed());
    if (items.size() == 1)
        return op + items.first();
    return op + QStringLiteral("{ %1 }").arg(items.join(QStringLiteral(", ")));
}

bool isIp6(const QString &address)
{
    // "10.0.0.5:80" (a NAT target with a port) is IPv4; IPv6 has two colons
    // at least, or is bracketed with a port: "[fd00::5]:80".
    return address.count(u':') >= 2 || address.startsWith(u'[') || address.startsWith(QLatin1String("!["));
}

QString portProto(const QString &protocol)
{
    const QStringList p = protocol.split(u',', Qt::SkipEmptyParts);
    if (p.size() == 1 && (p.first() == QLatin1String("tcp") || p.first() == QLatin1String("udp")
                          || p.first() == QLatin1String("sctp") || p.first() == QLatin1String("udplite")))
        return p.first();
    return QStringLiteral("th");
}

} // namespace

QString nftQuote(const QString &s)
{
    QString q = s;
    q.replace(u'\\', QStringLiteral("\\\\")).replace(u'"', QStringLiteral("\\\""));
    return u'"' + q + u'"';
}

Rule Rule::parse(const QString &text)
{
    Rule r;
    r.counter = false;
    const QStringList t = tokenize(text);
    QStringList extra;
    const int n = int(t.size());
    int i = 0;
    // A value after an optional "!=".
    const auto value = [&](bool *negated) -> QString {
        *negated = false;
        if (i < n && t.at(i) == QLatin1String("!=")) {
            *negated = true;
            ++i;
        } else if (i < n && t.at(i) == QLatin1String("==")) {
            ++i;
        }
        return i < n ? valueOf(t.at(i++)) : QString();
    };
    const auto takeExtra = [&] {
        // An expression we have no field for: up to the next known keyword.
        QStringList run{t.at(i++)};
        while (i < n && !starters().contains(t.at(i)))
            run << t.at(i++);
        extra << run.join(u' ');
    };
    while (i < n) {
        const QString w = t.at(i);
        bool ng = false;
        if (w == QLatin1String("iifname") || w == QLatin1String("iif")) {
            ++i;
            const QString v = value(&ng);
            r.inInterface = neg(ng, v);
        } else if (w == QLatin1String("oifname") || w == QLatin1String("oif")) {
            ++i;
            const QString v = value(&ng);
            r.outInterface = neg(ng, v);
        } else if ((w == QLatin1String("ip") || w == QLatin1String("ip6")) && i + 1 < n
                   && (t.at(i + 1) == QLatin1String("saddr") || t.at(i + 1) == QLatin1String("daddr"))) {
            const bool src = t.at(i + 1) == QLatin1String("saddr");
            i += 2;
            const QString v = value(&ng);
            if (v.startsWith(u'@'))
                (src ? r.srcList : r.dstList) = neg(ng, v.mid(1));
            else
                (src ? r.srcAddress : r.dstAddress) = neg(ng, v);
        } else if ((w == QLatin1String("ip") && i + 1 < n && t.at(i + 1) == QLatin1String("protocol"))
                   || (w == QLatin1String("ip6") && i + 1 < n && t.at(i + 1) == QLatin1String("nexthdr"))) {
            i += 2;
            const QString v = value(&ng);
            r.protocol = neg(ng, v == QLatin1String("ipv6-icmp") ? QStringLiteral("icmpv6") : v);
        } else if (w == QLatin1String("meta") && i + 1 < n && t.at(i + 1) == QLatin1String("l4proto")) {
            i += 2;
            const QString v = value(&ng);
            r.protocol = neg(ng, v == QLatin1String("ipv6-icmp") ? QStringLiteral("icmpv6") : v);
        } else if (w == QLatin1String("meta") && i + 1 < n && t.at(i + 1) == QLatin1String("nfproto")) {
            i += 2;
            r.family = value(&ng);
        } else if (w == QLatin1String("meta") && i + 2 < n && t.at(i + 1) == QLatin1String("mark") && t.at(i + 2) == QLatin1String("set")) {
            i += 3;
            r.action = QStringLiteral("mark");
            r.actionArg = i < n ? t.at(i++) : QString();
        } else if ((w == QLatin1String("tcp") || w == QLatin1String("udp") || w == QLatin1String("sctp") || w == QLatin1String("th")
                    || w == QLatin1String("udplite"))
                   && i + 1 < n && (t.at(i + 1) == QLatin1String("sport") || t.at(i + 1) == QLatin1String("dport"))) {
            const bool src = t.at(i + 1) == QLatin1String("sport");
            i += 2;
            const QString v = value(&ng);
            (src ? r.srcPort : r.dstPort) = neg(ng, v);
            if (w != QLatin1String("th") && r.protocol.isEmpty())
                r.protocol = w;
        } else if (w == QLatin1String("ct") && i + 1 < n && t.at(i + 1) == QLatin1String("state")) {
            i += 2;
            const QString v = value(&ng);
            r.connectionState = neg(ng, v);
        } else if (w == QLatin1String("counter")) {
            ++i;
            r.counter = true;
            while (i + 1 < n && (t.at(i) == QLatin1String("packets") || t.at(i) == QLatin1String("bytes"))) {
                (t.at(i) == QLatin1String("packets") ? r.packets : r.bytes) = t.at(i + 1).toULongLong();
                i += 2;
            }
        } else if (w == QLatin1String("log")) {
            ++i;
            r.log = true;
            while (i + 1 < n && (t.at(i) == QLatin1String("prefix") || t.at(i) == QLatin1String("level")
                                 || t.at(i) == QLatin1String("flags") || t.at(i) == QLatin1String("group"))) {
                if (t.at(i) == QLatin1String("prefix"))
                    r.logPrefix = unquote(t.at(i + 1));
                else
                    extra << QStringLiteral("log %1 %2").arg(t.at(i), t.at(i + 1));
                i += 2;
            }
        } else if (w == QLatin1String("limit")) {
            ++i;
            QStringList parts;
            if (i < n && t.at(i) == QLatin1String("rate"))
                ++i;
            while (i < n && !starters().contains(t.at(i)))
                parts << t.at(i++);
            r.limit = parts.join(u' ');
        } else if (w == QLatin1String("accept") || w == QLatin1String("drop") || w == QLatin1String("return")
                   || w == QLatin1String("notrack") || w == QLatin1String("continue")) {
            r.action = w == QLatin1String("continue") ? QString() : w;
            ++i;
        } else if (w == QLatin1String("reject")) {
            r.action = w;
            ++i;
            if (i + 1 < n && t.at(i) == QLatin1String("with")) {
                // "with tcp reset", "with icmpx admin-prohibited",
                // "with icmp type host-unreachable"
                ++i;
                QStringList parts;
                if (i < n)
                    parts << t.at(i++);
                if (i < n && parts.first() != QLatin1String("tcp") && t.at(i) == QLatin1String("type"))
                    ++i;
                if (i < n && !starters().contains(t.at(i)))
                    parts << t.at(i++);
                else if (i < n && parts.first() == QLatin1String("tcp"))
                    parts << t.at(i++);
                r.actionArg = parts.join(u' ');
            }
        } else if (w == QLatin1String("jump") || w == QLatin1String("goto")) {
            r.action = w;
            ++i;
            r.actionArg = i < n ? unquote(t.at(i++)) : QString();
        } else if (w == QLatin1String("masquerade") || w == QLatin1String("redirect")) {
            r.action = w;
            ++i;
            while (i < n && !starters().contains(t.at(i))) {
                if (t.at(i) == QLatin1String("to") && i + 1 < n) {
                    QString v = t.at(i + 1);
                    r.toPorts = v.startsWith(u':') ? v.mid(1) : v;
                    i += 2;
                } else {
                    r.actionArg += (r.actionArg.isEmpty() ? QString() : QStringLiteral(" ")) + t.at(i++); // random, persistent
                }
            }
        } else if (w == QLatin1String("snat") || w == QLatin1String("dnat")) {
            r.action = w;
            ++i;
            if (i < n && (t.at(i) == QLatin1String("ip") || t.at(i) == QLatin1String("ip6")))
                ++i;
            if (i < n && t.at(i) == QLatin1String("to"))
                ++i;
            if (i < n)
                r.actionArg = t.at(i++);
        } else if (w == QLatin1String("comment")) {
            ++i;
            r.comment = i < n ? unquote(t.at(i++)) : QString();
        } else {
            takeExtra();
        }
    }
    r.extra = extra.join(u' ');
    return r;
}

QString Rule::toText(const QString &tableFamily, const SetFamily &setFamily) const
{
    QStringList p;
    const bool inet = tableFamily == QLatin1String("inet");
    const bool bridge = tableFamily == QLatin1String("bridge") || tableFamily == QLatin1String("netdev");
    if (!family.isEmpty())
        p << QStringLiteral("meta nfproto %1").arg(family);
    if (!inInterface.isEmpty())
        p << QStringLiteral("iifname %1").arg(setOrValue(inInterface, true));
    if (!outInterface.isEmpty())
        p << QStringLiteral("oifname %1").arg(setOrValue(outInterface, true));

    const auto addrKey = [&](const QString &value, bool list) {
        if (tableFamily == QLatin1String("ip6"))
            return QStringLiteral("ip6");
        if (tableFamily == QLatin1String("ip"))
            return QStringLiteral("ip");
        if (list) {
            QString name = value.startsWith(u'!') ? value.mid(1) : value;
            return setFamily && setFamily(name) == QLatin1String("ipv6") ? QStringLiteral("ip6") : QStringLiteral("ip");
        }
        return isIp6(value) ? QStringLiteral("ip6") : QStringLiteral("ip");
    };
    if (!srcAddress.isEmpty())
        p << QStringLiteral("%1 saddr %2").arg(addrKey(srcAddress, false), setOrValue(srcAddress, false));
    if (!dstAddress.isEmpty())
        p << QStringLiteral("%1 daddr %2").arg(addrKey(dstAddress, false), setOrValue(dstAddress, false));
    const auto listMatch = [&](const QString &list, const char *dir) {
        const bool ng = list.startsWith(u'!');
        const QString name = ng ? list.mid(1) : list;
        return QStringLiteral("%1 %2 %3@%4").arg(addrKey(list, true), QLatin1String(dir), ng ? QStringLiteral("!= ") : QString(), name);
    };
    if (!srcList.isEmpty())
        p << listMatch(srcList, "saddr");
    if (!dstList.isEmpty())
        p << listMatch(dstList, "daddr");

    const bool ports = !srcPort.isEmpty() || !dstPort.isEmpty();
    if (!protocol.isEmpty()) {
        const QString proto = portProto(protocol);
        // With ports and a single port protocol, "tcp dport" says both.
        if (!ports || proto == QLatin1String("th")) {
            QString v = protocol;
            if (tableFamily == QLatin1String("ip") && !v.contains(u','))
                p << QStringLiteral("ip protocol %1").arg(setOrValue(v, false));
            else if (tableFamily == QLatin1String("ip6") && !v.contains(u','))
                p << QStringLiteral("ip6 nexthdr %1").arg(setOrValue(v == QLatin1String("icmpv6") ? QStringLiteral("ipv6-icmp") : v, false));
            else
                p << QStringLiteral("meta l4proto %1").arg(setOrValue(v == QLatin1String("icmpv6") ? QStringLiteral("ipv6-icmp") : v, false));
        }
        if (!srcPort.isEmpty())
            p << QStringLiteral("%1 sport %2").arg(proto, setOrValue(srcPort, false));
        if (!dstPort.isEmpty())
            p << QStringLiteral("%1 dport %2").arg(proto, setOrValue(dstPort, false));
    } else if (ports) {
        // Ports without a protocol: TCP and UDP alike.
        p << QStringLiteral("meta l4proto { tcp, udp }");
        if (!srcPort.isEmpty())
            p << QStringLiteral("th sport %1").arg(setOrValue(srcPort, false));
        if (!dstPort.isEmpty())
            p << QStringLiteral("th dport %1").arg(setOrValue(dstPort, false));
    }
    if (!connectionState.isEmpty() && !bridge) {
        QString v = connectionState;
        v.remove(u' ');
        p << QStringLiteral("ct state %1").arg(v.startsWith(u'!') ? QStringLiteral("!= ") + v.mid(1) : v);
    }
    if (!extra.isEmpty())
        p << extra;
    if (!limit.isEmpty())
        p << QStringLiteral("limit rate %1").arg(limit);
    if (counter)
        p << QStringLiteral("counter");
    if (log)
        p << (logPrefix.isEmpty() ? QStringLiteral("log") : QStringLiteral("log prefix %1").arg(nftQuote(logPrefix)));

    const QString natFamily = inet ? (isIp6(actionArg) ? QStringLiteral(" ip6") : QStringLiteral(" ip")) : QString();
    if (action == QLatin1String("reject"))
        p << (actionArg.isEmpty() ? QStringLiteral("reject") : QStringLiteral("reject with %1").arg(actionArg));
    else if (action == QLatin1String("jump") || action == QLatin1String("goto"))
        p << QStringLiteral("%1 %2").arg(action, actionArg);
    else if (action == QLatin1String("masquerade") || action == QLatin1String("redirect"))
        p << action + (toPorts.isEmpty() ? QString() : QStringLiteral(" to :%1").arg(toPorts))
                 + (actionArg.isEmpty() ? QString() : u' ' + actionArg);
    else if (action == QLatin1String("snat") || action == QLatin1String("dnat")) {
        // An IPv6 address with a port is written [addr]:port.
        p << QStringLiteral("%1%2 to %3").arg(action, natFamily, actionArg);
    } else if (action == QLatin1String("mark"))
        p << QStringLiteral("meta mark set %1").arg(actionArg);
    else if (!action.isEmpty())
        p << action;
    if (!comment.isEmpty())
        p << QStringLiteral("comment %1").arg(nftQuote(comment));
    return p.join(u' ');
}

QString Rule::actionText() const
{
    if (action.isEmpty())
        return log ? QStringLiteral("log") : QStringLiteral("passthrough");
    if (action == QLatin1String("dnat"))
        return QStringLiteral("dst-nat to %1").arg(actionArg);
    if (action == QLatin1String("snat"))
        return QStringLiteral("src-nat to %1").arg(actionArg);
    if (action == QLatin1String("masquerade"))
        return toPorts.isEmpty() ? QStringLiteral("masquerade") : QStringLiteral("masquerade to :%1").arg(toPorts);
    if (action == QLatin1String("redirect"))
        return QStringLiteral("redirect to :%1").arg(toPorts);
    if (action == QLatin1String("jump") || action == QLatin1String("goto"))
        return QStringLiteral("%1 %2").arg(action, actionArg);
    if (action == QLatin1String("mark"))
        return QStringLiteral("mark %1").arg(actionArg);
    if (action == QLatin1String("reject") && !actionArg.isEmpty())
        return QStringLiteral("reject (%1)").arg(actionArg);
    return action;
}

QString Rule::summary() const
{
    QStringList s;
    if (!protocol.isEmpty())
        s << protocol;
    if (!srcAddress.isEmpty() || !srcList.isEmpty())
        s << QStringLiteral("from %1").arg(srcAddress.isEmpty() ? u'@' + srcList : srcAddress);
    if (!dstAddress.isEmpty() || !dstList.isEmpty())
        s << QStringLiteral("to %1").arg(dstAddress.isEmpty() ? u'@' + dstList : dstAddress);
    if (!dstPort.isEmpty())
        s << QStringLiteral("port %1").arg(dstPort);
    if (!inInterface.isEmpty())
        s << QStringLiteral("in %1").arg(inInterface);
    if (!outInterface.isEmpty())
        s << QStringLiteral("out %1").arg(outInterface);
    if (!connectionState.isEmpty())
        s << connectionState;
    if (!extra.isEmpty())
        s << extra;
    return s.join(u' ');
}

QJsonObject Rule::toJson() const
{
    QJsonObject o;
    const auto put = [&o](const char *k, const QString &v) {
        if (!v.isEmpty())
            o.insert(QLatin1String(k), v);
    };
    put("chain", chain);
    if (disabled)
        o.insert(QStringLiteral("disabled"), true);
    put("family", family);
    put("srcAddress", srcAddress);
    put("dstAddress", dstAddress);
    put("srcList", srcList);
    put("dstList", dstList);
    put("protocol", protocol);
    put("srcPort", srcPort);
    put("dstPort", dstPort);
    put("inInterface", inInterface);
    put("outInterface", outInterface);
    put("connectionState", connectionState);
    put("limit", limit);
    put("extra", extra);
    if (!counter)
        o.insert(QStringLiteral("counter"), false);
    if (log)
        o.insert(QStringLiteral("log"), true);
    put("logPrefix", logPrefix);
    put("action", action);
    put("actionArg", actionArg);
    put("toPorts", toPorts);
    put("comment", comment);
    return o;
}

Rule Rule::fromJson(const QJsonObject &o)
{
    Rule r;
    const auto get = [&o](const char *k) { return o.value(QLatin1String(k)).toString(); };
    r.chain = get("chain");
    r.disabled = o.value(QStringLiteral("disabled")).toBool();
    r.family = get("family");
    r.srcAddress = get("srcAddress");
    r.dstAddress = get("dstAddress");
    r.srcList = get("srcList");
    r.dstList = get("dstList");
    r.protocol = get("protocol");
    r.srcPort = get("srcPort");
    r.dstPort = get("dstPort");
    r.inInterface = get("inInterface");
    r.outInterface = get("outInterface");
    r.connectionState = get("connectionState");
    r.limit = get("limit");
    r.extra = get("extra");
    r.counter = o.value(QStringLiteral("counter")).toBool(true);
    r.log = o.value(QStringLiteral("log")).toBool();
    r.logPrefix = get("logPrefix");
    r.action = get("action");
    r.actionArg = get("actionArg");
    r.toPorts = get("toPorts");
    r.comment = get("comment");
    return r;
}
