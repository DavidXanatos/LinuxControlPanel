#pragma once

#include <QList>
#include <QString>

//
// The kernel's connection tracking table -- what WinBox shows under
// Firewall > Connections -- read straight over netlink (ctnetlink), as
// "conntrack -L" does, so no tool needs to be installed. Needs root.
//
namespace Conntrack {

struct Tuple
{
    QString src, dst;
    quint16 sport = 0, dport = 0;
};

struct Entry
{
    int family = 0;        // AF_INET, AF_INET6
    int protocol = 0;      // IPPROTO_*
    Tuple orig, reply;
    QString tcpState;      // ESTABLISHED, TIME_WAIT, ...
    quint32 timeout = 0;
    quint32 mark = 0;
    quint32 status = 0;
    quint64 origPackets = 0, origBytes = 0, replyPackets = 0, replyBytes = 0;
    bool assured() const { return status & 4; }
    bool seenReply() const { return status & 2; }
    bool srcNat() const { return status & 16; }
    bool dstNat() const { return status & 32; }
    QString protocolName() const;
};

struct Table
{
    QList<Entry> entries;
    QString error;
};

Table dump();
/// Removes it, so its next packet is judged again (as a new connection).
bool remove(const Entry &e, QString *error);

} // namespace Conntrack
