#include "core/Conntrack.h"

#include <QByteArray>
#include <QHostAddress>

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <linux/netfilter/nfnetlink.h>
#include <linux/netfilter/nfnetlink_conntrack.h>
#include <linux/netlink.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

struct Attr
{
    int type;
    QByteArray data;
};

QList<Attr> attrs(const char *p, int len)
{
    QList<Attr> out;
    while (len >= int(sizeof(nlattr))) {
        const auto *a = reinterpret_cast<const nlattr *>(p);
        if (a->nla_len < sizeof(nlattr) || a->nla_len > len)
            break;
        out << Attr{a->nla_type & NLA_TYPE_MASK, QByteArray(p + NLA_HDRLEN, a->nla_len - NLA_HDRLEN)};
        const int step = NLA_ALIGN(a->nla_len);
        p += step;
        len -= step;
    }
    return out;
}

quint32 be32(const QByteArray &d)
{
    quint32 v = 0;
    if (d.size() >= 4)
        std::memcpy(&v, d.constData(), 4);
    return ntohl(v);
}

quint64 be64(const QByteArray &d)
{
    quint64 v = 0;
    if (d.size() >= 8)
        for (int i = 0; i < 8; ++i)
            v = (v << 8) | quint8(d.at(i));
    return v;
}

quint16 be16(const QByteArray &d)
{
    return d.size() >= 2 ? quint16((quint8(d.at(0)) << 8) | quint8(d.at(1))) : 0;
}

void tuple(const QByteArray &data, Conntrack::Tuple &t, int &proto)
{
    for (const Attr &a : attrs(data.constData(), int(data.size()))) {
        if (a.type == CTA_TUPLE_IP) {
            for (const Attr &ip : attrs(a.data.constData(), int(a.data.size()))) {
                if (ip.type == CTA_IP_V4_SRC || ip.type == CTA_IP_V4_DST) {
                    const QString s = QHostAddress(be32(ip.data)).toString();
                    (ip.type == CTA_IP_V4_SRC ? t.src : t.dst) = s;
                } else if ((ip.type == CTA_IP_V6_SRC || ip.type == CTA_IP_V6_DST) && ip.data.size() == 16) {
                    const QString s = QHostAddress(reinterpret_cast<const quint8 *>(ip.data.constData())).toString();
                    (ip.type == CTA_IP_V6_SRC ? t.src : t.dst) = s;
                }
            }
        } else if (a.type == CTA_TUPLE_PROTO) {
            for (const Attr &pr : attrs(a.data.constData(), int(a.data.size()))) {
                if (pr.type == CTA_PROTO_NUM && !pr.data.isEmpty())
                    proto = quint8(pr.data.at(0));
                else if (pr.type == CTA_PROTO_SRC_PORT)
                    t.sport = be16(pr.data);
                else if (pr.type == CTA_PROTO_DST_PORT)
                    t.dport = be16(pr.data);
            }
        }
    }
}

const char *tcpState(int s)
{
    static const char *const names[] = {"NONE", "SYN_SENT", "SYN_RECV", "ESTABLISHED", "FIN_WAIT", "CLOSE_WAIT",
                                        "LAST_ACK", "TIME_WAIT", "CLOSE", "SYN_SENT2"};
    return s >= 0 && s < 10 ? names[s] : "?";
}

class Socket
{
public:
    Socket() : fd(::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_NETFILTER))
    {
        if (fd >= 0) {
            sockaddr_nl addr{};
            addr.nl_family = AF_NETLINK;
            if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
                ::close(fd);
                fd = -1;
            }
            timeval tv{5, 0};
            ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        }
    }
    ~Socket()
    {
        if (fd >= 0)
            ::close(fd);
    }
    int fd;
};

void putAttr(QByteArray &buf, int type, const void *data, int len)
{
    nlattr a{};
    a.nla_len = quint16(NLA_HDRLEN + len);
    a.nla_type = quint16(type);
    buf.append(reinterpret_cast<const char *>(&a), sizeof a);
    buf.append(static_cast<const char *>(data), len);
    buf.append(QByteArray(NLA_ALIGN(a.nla_len) - a.nla_len, '\0'));
}

QByteArray nested(int type, const QByteArray &inner)
{
    QByteArray b;
    putAttr(b, type | NLA_F_NESTED, inner.constData(), int(inner.size()));
    return b;
}

QByteArray tupleAttr(int type, int family, int proto, const Conntrack::Tuple &t)
{
    QByteArray ip;
    if (family == AF_INET) {
        const quint32 s = htonl(QHostAddress(t.src).toIPv4Address()), d = htonl(QHostAddress(t.dst).toIPv4Address());
        putAttr(ip, CTA_IP_V4_SRC, &s, 4);
        putAttr(ip, CTA_IP_V4_DST, &d, 4);
    } else {
        const Q_IPV6ADDR s = QHostAddress(t.src).toIPv6Address(), d = QHostAddress(t.dst).toIPv6Address();
        putAttr(ip, CTA_IP_V6_SRC, s.c, 16);
        putAttr(ip, CTA_IP_V6_DST, d.c, 16);
    }
    QByteArray pr;
    const quint8 p = quint8(proto);
    putAttr(pr, CTA_PROTO_NUM, &p, 1);
    if (proto == IPPROTO_TCP || proto == IPPROTO_UDP || proto == IPPROTO_SCTP || proto == IPPROTO_UDPLITE) {
        const quint16 sp = htons(t.sport), dp = htons(t.dport);
        putAttr(pr, CTA_PROTO_SRC_PORT, &sp, 2);
        putAttr(pr, CTA_PROTO_DST_PORT, &dp, 2);
    }
    return nested(type, nested(CTA_TUPLE_IP, ip) + nested(CTA_TUPLE_PROTO, pr));
}

QByteArray message(int msgType, int flags, int family, const QByteArray &payload)
{
    QByteArray b;
    nlmsghdr h{};
    h.nlmsg_len = quint32(NLMSG_LENGTH(sizeof(nfgenmsg)) + payload.size());
    h.nlmsg_type = quint16((NFNL_SUBSYS_CTNETLINK << 8) | msgType);
    h.nlmsg_flags = quint16(flags);
    h.nlmsg_seq = 1;
    nfgenmsg g{};
    g.nfgen_family = quint8(family);
    g.version = NFNETLINK_V0;
    b.append(reinterpret_cast<const char *>(&h), sizeof h);
    b.append(reinterpret_cast<const char *>(&g), sizeof g);
    b.append(payload);
    return b;
}

QString errorText(int err)
{
    if (err == EPERM || err == EACCES)
        return QStringLiteral("Reading the connections needs root.");
    if (err == ENOENT || err == EOPNOTSUPP || err == EPROTONOSUPPORT)
        return QStringLiteral("Connection tracking is not loaded: no firewall rule uses it yet.");
    return QString::fromLocal8Bit(std::strerror(err));
}

} // namespace

QString Conntrack::Entry::protocolName() const
{
    switch (protocol) {
    case IPPROTO_TCP: return QStringLiteral("tcp");
    case IPPROTO_UDP: return QStringLiteral("udp");
    case IPPROTO_ICMP: return QStringLiteral("icmp");
    case IPPROTO_ICMPV6: return QStringLiteral("icmpv6");
    case IPPROTO_SCTP: return QStringLiteral("sctp");
    case IPPROTO_GRE: return QStringLiteral("gre");
    case IPPROTO_ESP: return QStringLiteral("esp");
    case IPPROTO_UDPLITE: return QStringLiteral("udplite");
    default: return QString::number(protocol);
    }
}

Conntrack::Table Conntrack::dump()
{
    Table t;
    Socket s;
    if (s.fd < 0) {
        t.error = errorText(errno);
        return t;
    }
    const QByteArray req = message(IPCTNL_MSG_CT_GET, NLM_F_REQUEST | NLM_F_DUMP, AF_UNSPEC, {});
    if (::send(s.fd, req.constData(), size_t(req.size()), 0) < 0) {
        t.error = errorText(errno);
        return t;
    }
    QByteArray buf(1 << 16, '\0');
    for (;;) {
        const ssize_t n = ::recv(s.fd, buf.data(), size_t(buf.size()), 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            t.error = errorText(errno);
            return t;
        }
        int len = int(n);
        for (auto *h = reinterpret_cast<nlmsghdr *>(buf.data()); NLMSG_OK(h, quint32(len)); h = NLMSG_NEXT(h, len)) {
            if (h->nlmsg_type == NLMSG_DONE)
                return t;
            if (h->nlmsg_type == NLMSG_ERROR) {
                const auto *e = static_cast<const nlmsgerr *>(NLMSG_DATA(h));
                if (e->error != 0)
                    t.error = errorText(-e->error);
                return t;
            }
            const auto *g = static_cast<const nfgenmsg *>(NLMSG_DATA(h));
            Entry e;
            e.family = g->nfgen_family;
            const char *p = static_cast<const char *>(NLMSG_DATA(h)) + NLMSG_ALIGN(sizeof(nfgenmsg));
            const int alen = int(h->nlmsg_len - NLMSG_LENGTH(sizeof(nfgenmsg)));
            for (const Attr &a : attrs(p, alen)) {
                int proto = 0;
                switch (a.type) {
                case CTA_TUPLE_ORIG:
                    tuple(a.data, e.orig, proto);
                    e.protocol = proto;
                    break;
                case CTA_TUPLE_REPLY:
                    tuple(a.data, e.reply, proto);
                    break;
                case CTA_STATUS: e.status = be32(a.data); break;
                case CTA_TIMEOUT: e.timeout = be32(a.data); break;
                case CTA_MARK: e.mark = be32(a.data); break;
                case CTA_PROTOINFO:
                    for (const Attr &pi : attrs(a.data.constData(), int(a.data.size())))
                        if (pi.type == CTA_PROTOINFO_TCP)
                            for (const Attr &tcp : attrs(pi.data.constData(), int(pi.data.size())))
                                if (tcp.type == CTA_PROTOINFO_TCP_STATE && !tcp.data.isEmpty())
                                    e.tcpState = QLatin1String(tcpState(quint8(tcp.data.at(0))));
                    break;
                case CTA_COUNTERS_ORIG:
                case CTA_COUNTERS_REPLY:
                    for (const Attr &c : attrs(a.data.constData(), int(a.data.size()))) {
                        const bool orig = a.type == CTA_COUNTERS_ORIG;
                        if (c.type == CTA_COUNTERS_PACKETS)
                            (orig ? e.origPackets : e.replyPackets) = be64(c.data);
                        else if (c.type == CTA_COUNTERS_BYTES)
                            (orig ? e.origBytes : e.replyBytes) = be64(c.data);
                    }
                    break;
                default: break;
                }
            }
            t.entries << e;
        }
    }
}

bool Conntrack::remove(const Entry &e, QString *error)
{
    Socket s;
    if (s.fd < 0) {
        if (error)
            *error = errorText(errno);
        return false;
    }
    const QByteArray req = message(IPCTNL_MSG_CT_DELETE, NLM_F_REQUEST | NLM_F_ACK, e.family,
                                   tupleAttr(CTA_TUPLE_ORIG, e.family, e.protocol, e.orig));
    if (::send(s.fd, req.constData(), size_t(req.size()), 0) < 0) {
        if (error)
            *error = errorText(errno);
        return false;
    }
    QByteArray buf(8192, '\0');
    const ssize_t n = ::recv(s.fd, buf.data(), size_t(buf.size()), 0);
    if (n < 0) {
        if (error)
            *error = errorText(errno);
        return false;
    }
    const auto *h = reinterpret_cast<const nlmsghdr *>(buf.constData());
    if (h->nlmsg_type == NLMSG_ERROR) {
        const auto *er = static_cast<const nlmsgerr *>(NLMSG_DATA(h));
        if (er->error != 0) {
            if (error)
                *error = errorText(-er->error);
            return false;
        }
    }
    return true;
}
