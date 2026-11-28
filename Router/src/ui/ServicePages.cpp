#include "ui/ServicePages.h"

#include "core/Dnsmasq.h"
#include "core/Net.h"
#include "core/NmCfg.h"
#include "core/SafeMode.h"
#include "ui/Context.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int KeyRole = Qt::UserRole + 99;
constexpr int IndexRole = Qt::UserRole;

/// The interface's first IPv4 address with its prefix: "192.168.88.1/24".
QString ipv4Of(const QString &iface)
{
    for (const Net::Address &a : Net::addresses())
        if (a.interface == iface && a.family == QLatin1String("inet"))
            return a.address;
    return QString();
}

/// A pool for the interface's network: .10 to the last but one.
QPair<QString, QString> suggestedRange(const QString &cidr)
{
    const auto subnet = QHostAddress::parseSubnet(cidr);
    if (subnet.first.protocol() != QAbstractSocket::IPv4Protocol || subnet.second > 30)
        return {};
    const quint32 mask = subnet.second == 0 ? 0 : ~quint32(0) << (32 - subnet.second);
    const quint32 net = subnet.first.toIPv4Address() & mask;
    const quint32 broadcast = net | ~mask;
    const quint32 start = qMin(net + 10, broadcast - 1);
    return {QHostAddress(start).toString(), QHostAddress(broadcast - 1).toString()};
}

QString maskOf(const QString &cidr)
{
    const int len = cidr.section(u'/', 1).toInt();
    if (len <= 0 || len > 32)
        return QString();
    return QHostAddress(~quint32(0) << (32 - len)).toString();
}

QStringList splitList(const QString &s)
{
    QStringList out;
    for (const QString &p : s.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts))
        out << p;
    return out;
}

} // namespace

// ========================================================= DhcpClientPage

DhcpClientPage::DhcpClientPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("DHCP Client"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add"), [this] { add(); }, QStringLiteral("Let an interface take its address by DHCP"));
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); });
    addTool("view-refresh", QStringLiteral("Renew"), [this] { renew(); }, QStringLiteral("Ask the DHCP server again"));
    addList({QStringLiteral("Interface"), QStringLiteral("Profile"), QStringLiteral("Status"), QStringLiteral("Address"),
             QStringLiteral("Gateway"), QStringLiteral("DNS Servers"), QStringLiteral("DHCP Server"), QStringLiteral("Lease Time"),
             QStringLiteral("Domain")});
    connect(ctx, &Context::networkChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void DhcpClientPage::refresh()
{
    beginRefill();
    m_list->clear();
    for (const NmCfg::Connection &c : m_ctx->profiles) {
        if (c.ipv4Method != QLatin1String("auto") || c.type == QLatin1String("loopback"))
            continue;
        const QString iface = c.iface();
        const QMap<QString, QString> lease = c.active ? NmCfg::dhcpLease(c.device) : QMap<QString, QString>();
        const QString status = !c.active ? QStringLiteral("not active") : lease.contains(QStringLiteral("ip_address")) ? QStringLiteral("bound")
                                                                                                                      : QStringLiteral("searching…");
        QString leaseTime = lease.value(QStringLiteral("dhcp_lease_time"));
        if (!leaseTime.isEmpty())
            leaseTime = QStringLiteral("%1 s").arg(leaseTime);
        auto *it = new QTreeWidgetItem(m_list, {iface, c.name, status, lease.value(QStringLiteral("ip_address")),
                                                lease.value(QStringLiteral("routers")), lease.value(QStringLiteral("domain_name_servers")),
                                                lease.value(QStringLiteral("dhcp_server_identifier")), leaseTime,
                                                lease.value(QStringLiteral("domain_name"))});
        it->setData(0, IndexRole, c.uuid);
        it->setData(0, KeyRole, c.uuid);
    }
    endRefill();
    setStatus(m_ctx->nmAvailable ? QStringLiteral("NetworkManager's DHCP client, on the profiles set to automatic (DHCP) addresses")
                                 : QStringLiteral("NetworkManager is not running"));
}

void DhcpClientPage::add()
{
    QStringList ifs;
    for (const QString &i : m_ctx->interfaceNames())
        if (const NmCfg::Connection *c = m_ctx->profileFor(i))
            if (c->ipv4Method != QLatin1String("auto"))
                ifs << i;
    if (ifs.isEmpty()) {
        Ui::error(this, QStringLiteral("DHCP Client"), QStringLiteral("Every interface with a NetworkManager profile uses DHCP already."));
        return;
    }
    Ui::Form f(QStringLiteral("DHCP Client"), this);
    f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), ifs);
    f.note(QStringLiteral("Its static addresses stay, next to the one from DHCP."));
    if (f.exec() != QDialog::Accepted)
        return;
    const NmCfg::Connection *c = m_ctx->profileFor(f.value(QStringLiteral("iface")));
    if (!c)
        return;
    const NmCfg::Connection conn = *c;
    m_ctx->change([conn] {
        Cmd::Result r = NmCfg::modify(conn.uuid, {QStringLiteral("ipv4.method"), QStringLiteral("auto")});
        if (r.ok() && conn.active)
            r = NmCfg::reapply(conn.device);
        return r;
    }, QStringLiteral("DHCP Client"), QStringLiteral("nmcli"),
                  {QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), conn.uuid, QStringLiteral("ipv4.method"),
                   conn.ipv4Method.isEmpty() ? QStringLiteral("disabled") : conn.ipv4Method});
    refresh();
}

void DhcpClientPage::remove()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString uuid = it->data(0, IndexRole).toString();
    NmCfg::Connection conn;
    for (const NmCfg::Connection &c : m_ctx->profiles)
        if (c.uuid == uuid)
            conn = c;
    const QString method = conn.ipv4Addresses.isEmpty() ? QStringLiteral("disabled") : QStringLiteral("manual");
    if (!Ui::confirm(this, QStringLiteral("DHCP Client"),
                     QStringLiteral("Stop taking an address by DHCP on %1? It keeps %2.")
                         .arg(it->text(0), conn.ipv4Addresses.isEmpty() ? QStringLiteral("no IPv4 address") : conn.ipv4Addresses.join(QStringLiteral(", "))),
                     QStringLiteral("Stop DHCP")))
        return;
    m_ctx->change([conn, method] {
        Cmd::Result r = NmCfg::modify(conn.uuid, {QStringLiteral("ipv4.method"), method});
        if (r.ok() && conn.active)
            r = NmCfg::reapply(conn.device);
        return r;
    }, QStringLiteral("DHCP Client"), QStringLiteral("nmcli"),
                  {QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), conn.uuid, QStringLiteral("ipv4.method"), QStringLiteral("auto")});
    refresh();
}

void DhcpClientPage::renew()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString uuid = it->data(0, IndexRole).toString();
    m_ctx->change([uuid] { return NmCfg::up(uuid); }, QStringLiteral("Renew"));
    refresh();
}

// ========================================================= DhcpServerPage

DhcpServerPage::DhcpServerPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("DHCP Server"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add"), [this] { m_tabs->currentIndex() == 2 ? addStatic() : addServer(); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { removeItem(); });
    addTool("dialog-ok-apply", QStringLiteral("Enable"), [this] { toggleServer(false); });
    addTool("dialog-cancel", QStringLiteral("Disable"), [this] { toggleServer(true); });
    addTool("document-properties", QStringLiteral("Edit…"), [this] { editServer(); });
    addTool("bookmark-new", QStringLiteral("Make Static"), [this] { makeStatic(); }, QStringLiteral("Always give this client this address"));
    addList({QStringLiteral("Name"), QStringLiteral("Interface"), QStringLiteral("Address Pool"), QStringLiteral("Lease Time"),
             QStringLiteral("Gateway"), QStringLiteral("DNS Servers"), QStringLiteral("Domain"), QStringLiteral("State")});
    m_layout->removeWidget(m_list);
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(m_list, QStringLiteral("Servers"));
    m_leases = Ui::makeTree({QStringLiteral("Address"), QStringLiteral("MAC Address"), QStringLiteral("Host Name"), QStringLiteral("Expires"),
                             QStringLiteral("Client ID")},
                            m_tabs);
    m_tabs->addTab(m_leases, QStringLiteral("Leases"));
    m_static = Ui::makeTree({QStringLiteral("MAC Address"), QStringLiteral("Address"), QStringLiteral("Host Name"), QStringLiteral("Comment")}, m_tabs);
    m_tabs->addTab(m_static, QStringLiteral("Static Leases"));
    m_layout->insertWidget(1, m_tabs, 1);

    auto *serviceRow = new QWidget(this);
    auto *sr = new QHBoxLayout(serviceRow);
    sr->setContentsMargins(6, 4, 6, 4);
    m_service = new QLabel(serviceRow);
    sr->addWidget(m_service, 1);
    auto *on = new QPushButton(QStringLiteral("Start Service"), serviceRow);
    auto *off = new QPushButton(QStringLiteral("Stop Service"), serviceRow);
    connect(on, &QPushButton::clicked, this, [this] { setService(true); });
    connect(off, &QPushButton::clicked, this, [this] { setService(false); });
    sr->addWidget(on);
    sr->addWidget(off);
    m_layout->insertWidget(1, serviceRow);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this] { editServer(); });
    connect(ctx, &Context::dhcpChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void DhcpServerPage::refresh()
{
    m_ctx->loadDhcp();
    const Dnsmasq::Config &c = m_ctx->dhcp;
    beginRefill();
    m_list->clear();
    for (int i = 0; i < c.servers.size(); ++i) {
        const Dnsmasq::DhcpServer &s = c.servers.at(i);
        auto *it = new QTreeWidgetItem(m_list, {s.name, s.interface, QStringLiteral("%1 – %2").arg(s.rangeStart, s.rangeEnd), s.leaseTime,
                                                s.gateway.isEmpty() ? QStringLiteral("(this machine)") : s.gateway,
                                                s.dnsServers.isEmpty() ? QStringLiteral("(this machine)") : s.dnsServers.join(QStringLiteral(", ")),
                                                s.domain, s.disabled ? QStringLiteral("disabled") : QStringLiteral("enabled")});
        it->setData(0, IndexRole, i);
        it->setData(0, KeyRole, s.name);
        if (s.disabled)
            for (int col = 0; col < 8; ++col)
                it->setForeground(col, m_list->palette().brush(QPalette::Disabled, QPalette::Text));
    }
    endRefill();
    m_leases->clear();
    for (const Dnsmasq::Lease &l : Dnsmasq::leases())
        new QTreeWidgetItem(m_leases, {l.address, l.mac, l.hostname, l.expires.isValid() ? QLocale().toString(l.expires, QLocale::ShortFormat) : QStringLiteral("never"),
                                       l.clientId});
    m_static->clear();
    for (int i = 0; i < c.leases.size(); ++i) {
        auto *it = new QTreeWidgetItem(m_static, {c.leases.at(i).mac, c.leases.at(i).address, c.leases.at(i).hostname, c.leases.at(i).comment});
        it->setData(0, IndexRole, i);
    }
    const QString state = Dnsmasq::serviceState();
    m_service->setText(QStringLiteral("Service (%1): %2%3")
                           .arg(Dnsmasq::unitName(), state.isEmpty() ? QStringLiteral("not set up") : state,
                                c.enabled ? QString() : QStringLiteral(" — turned off")));
    setStatus(QStringLiteral("%1 servers, %2 leases, %3 static leases. One dnsmasq of LinuxCP's own serves DHCP and DNS (IP > DNS).")
                  .arg(c.servers.size())
                  .arg(m_leases->topLevelItemCount())
                  .arg(c.leases.size()));
}

void DhcpServerPage::addServer()
{
    Ui::Form f(QStringLiteral("New DHCP Server"), this);
    QComboBox *iface = f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), m_ctx->interfaceNames());
    QLineEdit *name = f.line(QStringLiteral("name"), QStringLiteral("Name:"));
    QLineEdit *start = f.line(QStringLiteral("start"), QStringLiteral("Pool Start:"));
    QLineEdit *end = f.line(QStringLiteral("end"), QStringLiteral("Pool End:"));
    QLineEdit *mask = f.line(QStringLiteral("mask"), QStringLiteral("Netmask:"));
    f.line(QStringLiteral("lease"), QStringLiteral("Lease Time:"), QStringLiteral("12h"), QStringLiteral("12h, 1d, 30m, infinite"));
    QLineEdit *gw = f.line(QStringLiteral("gw"), QStringLiteral("Gateway:"), QString(), QStringLiteral("empty: this machine"));
    QLineEdit *dns = f.line(QStringLiteral("dns"), QStringLiteral("DNS Servers:"), QString(), QStringLiteral("empty: this machine (IP > DNS)"));
    f.line(QStringLiteral("domain"), QStringLiteral("Domain:"), m_ctx->dhcp.localDomain, QStringLiteral("lan"));
    QLabel *hint = new QLabel(&f);
    hint->setWordWrap(true);
    f.form()->addRow(hint);
    const auto suggest = [iface, name, start, end, mask, gw, dns, hint] {
        const QString cidr = ipv4Of(iface->currentText());
        name->setText(QStringLiteral("dhcp-%1").arg(iface->currentText()));
        if (cidr.isEmpty()) {
            hint->setText(QStringLiteral("%1 has no IPv4 address: give it one first (IP > Addresses), e.g. 192.168.88.1/24.").arg(iface->currentText()));
            return;
        }
        const auto range = suggestedRange(cidr);
        start->setText(range.first);
        end->setText(range.second);
        mask->setText(maskOf(cidr));
        gw->setPlaceholderText(QStringLiteral("empty: this machine (%1)").arg(cidr.section(u'/', 0, 0)));
        dns->setPlaceholderText(QStringLiteral("empty: this machine (%1)").arg(cidr.section(u'/', 0, 0)));
        hint->setText(QStringLiteral("%1 is %2.").arg(iface->currentText(), cidr));
    };
    connect(iface, &QComboBox::currentTextChanged, &f, suggest);
    suggest();
    f.setValidator([&f, this] {
        if (QHostAddress(f.value(QStringLiteral("start"))).isNull() || QHostAddress(f.value(QStringLiteral("end"))).isNull())
            return QStringLiteral("The pool needs a first and a last address.");
        for (const Dnsmasq::DhcpServer &s : m_ctx->dhcp.servers)
            if (s.name == f.value(QStringLiteral("name")))
                return QStringLiteral("There is a server of that name.");
        return QString();
    });
    if (f.exec() != QDialog::Accepted)
        return;
    Dnsmasq::DhcpServer s;
    s.name = f.value(QStringLiteral("name"));
    s.interface = f.value(QStringLiteral("iface"));
    s.rangeStart = f.value(QStringLiteral("start"));
    s.rangeEnd = f.value(QStringLiteral("end"));
    s.netmask = f.value(QStringLiteral("mask"));
    s.leaseTime = f.value(QStringLiteral("lease"));
    s.gateway = f.value(QStringLiteral("gw"));
    s.dnsServers = splitList(f.value(QStringLiteral("dns")));
    s.domain = f.value(QStringLiteral("domain"));
    m_ctx->dhcp.servers << s;
    m_ctx->dhcp.enabled = true;
    m_ctx->applyDhcp();
}

void DhcpServerPage::editServer()
{
    QTreeWidgetItem *it = m_list->currentItem();
    if (m_tabs->currentIndex() != 0 || !it)
        return;
    const int i = it->data(0, IndexRole).toInt();
    Dnsmasq::DhcpServer s = m_ctx->dhcp.servers.value(i);
    Ui::Form f(QStringLiteral("DHCP Server %1").arg(s.name), this);
    f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), m_ctx->interfaceNames(), s.interface, true);
    f.line(QStringLiteral("start"), QStringLiteral("Pool Start:"), s.rangeStart);
    f.line(QStringLiteral("end"), QStringLiteral("Pool End:"), s.rangeEnd);
    f.line(QStringLiteral("mask"), QStringLiteral("Netmask:"), s.netmask);
    f.line(QStringLiteral("lease"), QStringLiteral("Lease Time:"), s.leaseTime);
    f.line(QStringLiteral("gw"), QStringLiteral("Gateway:"), s.gateway, QStringLiteral("empty: this machine"));
    f.line(QStringLiteral("dns"), QStringLiteral("DNS Servers:"), s.dnsServers.join(QStringLiteral(", ")), QStringLiteral("empty: this machine"));
    f.line(QStringLiteral("domain"), QStringLiteral("Domain:"), s.domain);
    if (f.exec() != QDialog::Accepted)
        return;
    s.interface = f.value(QStringLiteral("iface"));
    s.rangeStart = f.value(QStringLiteral("start"));
    s.rangeEnd = f.value(QStringLiteral("end"));
    s.netmask = f.value(QStringLiteral("mask"));
    s.leaseTime = f.value(QStringLiteral("lease"));
    s.gateway = f.value(QStringLiteral("gw"));
    s.dnsServers = splitList(f.value(QStringLiteral("dns")));
    s.domain = f.value(QStringLiteral("domain"));
    m_ctx->dhcp.servers[i] = s;
    m_ctx->applyDhcp();
}

void DhcpServerPage::removeItem()
{
    if (m_tabs->currentIndex() == 0) {
        QTreeWidgetItem *it = m_list->currentItem();
        if (!it || !Ui::confirm(this, QStringLiteral("Remove"), QStringLiteral("Remove the DHCP server %1?").arg(it->text(0)), QStringLiteral("Remove")))
            return;
        m_ctx->dhcp.servers.removeAt(it->data(0, IndexRole).toInt());
        m_ctx->applyDhcp();
    } else if (m_tabs->currentIndex() == 2) {
        QTreeWidgetItem *it = m_static->currentItem();
        if (!it)
            return;
        m_ctx->dhcp.leases.removeAt(it->data(0, IndexRole).toInt());
        m_ctx->applyDhcp();
    }
}

void DhcpServerPage::toggleServer(bool disabled)
{
    QTreeWidgetItem *it = m_list->currentItem();
    if (m_tabs->currentIndex() != 0 || !it)
        return;
    m_ctx->dhcp.servers[it->data(0, IndexRole).toInt()].disabled = disabled;
    m_ctx->applyDhcp();
}

void DhcpServerPage::makeStatic()
{
    QTreeWidgetItem *it = m_leases->currentItem();
    if (!it) {
        m_tabs->setCurrentIndex(1);
        Ui::error(this, QStringLiteral("Make Static"), QStringLiteral("Select a lease on the Leases tab."));
        return;
    }
    for (const Dnsmasq::StaticLease &l : m_ctx->dhcp.leases)
        if (l.mac.compare(it->text(1), Qt::CaseInsensitive) == 0)
            return;
    m_ctx->dhcp.leases << Dnsmasq::StaticLease{it->text(1), it->text(0), it->text(2), QString(), QString()};
    m_ctx->applyDhcp();
    m_tabs->setCurrentIndex(2);
}

void DhcpServerPage::addStatic()
{
    Ui::Form f(QStringLiteral("Static Lease"), this);
    f.line(QStringLiteral("mac"), QStringLiteral("MAC Address:"), QString(), QStringLiteral("aa:bb:cc:dd:ee:ff"));
    f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("192.168.88.50"));
    f.line(QStringLiteral("host"), QStringLiteral("Host Name:"), QString(), QStringLiteral("printer (optional)"));
    f.line(QStringLiteral("comment"), QStringLiteral("Comment:"));
    f.setValidator([&f] {
        if (!QRegularExpression(QStringLiteral("^([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}$")).match(f.value(QStringLiteral("mac"))).hasMatch())
            return QStringLiteral("A MAC address as aa:bb:cc:dd:ee:ff.");
        if (QHostAddress(f.value(QStringLiteral("address"))).isNull())
            return QStringLiteral("An IP address.");
        return QString();
    });
    if (f.exec() != QDialog::Accepted)
        return;
    m_ctx->dhcp.leases << Dnsmasq::StaticLease{f.value(QStringLiteral("mac")), f.value(QStringLiteral("address")), f.value(QStringLiteral("host")),
                                               QString(), f.value(QStringLiteral("comment"))};
    m_ctx->applyDhcp();
}

void DhcpServerPage::setService(bool on)
{
    m_ctx->dhcp.enabled = on;
    m_ctx->applyDhcp();
}

// ================================================================ DnsPage

DnsPage::DnsPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("DNS"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add Static"), [this] { addEntry(); }, QStringLiteral("A name this server answers itself"));
    addTool("list-remove", QStringLiteral("Remove"), [this] { removeEntry(); });
    auto *settings = new QGroupBox(QStringLiteral("Settings"), this);
    auto *f = new QFormLayout(settings);
    m_enabled = new QCheckBox(QStringLiteral("DNS server and cache on this machine (port 53)"), settings);
    f->addRow(m_enabled);
    m_remote = new QCheckBox(QStringLiteral("Allow remote requests: answer every network, not only this machine and the DHCP servers' networks"),
                             settings);
    f->addRow(m_remote);
    m_upstream = new QLineEdit(settings);
    m_upstream->setPlaceholderText(QStringLiteral("empty: the system's (from /etc/resolv.conf); e.g. 1.1.1.1, 9.9.9.9"));
    f->addRow(QStringLiteral("Servers:"), m_upstream);
    m_cache = new QSpinBox(settings);
    m_cache->setRange(0, 100000);
    f->addRow(QStringLiteral("Cache Size (names):"), m_cache);
    m_domain = new QLineEdit(settings);
    m_domain->setPlaceholderText(QStringLiteral("lan: DHCP clients are then laptop.lan"));
    f->addRow(QStringLiteral("Local Domain:"), m_domain);
    auto *row = new QHBoxLayout;
    m_service = new QLabel(settings);
    row->addWidget(m_service, 1);
    auto *apply = new QPushButton(QStringLiteral("Apply"), settings);
    connect(apply, &QPushButton::clicked, this, &DnsPage::apply);
    row->addWidget(apply);
    f->addRow(row);
    m_system = new QLabel(settings);
    m_system->setWordWrap(true);
    f->addRow(QStringLiteral("This machine asks:"), m_system);
    m_layout->addWidget(settings);
    addList({QStringLiteral("Name"), QStringLiteral("Address / Target"), QStringLiteral("Type"), QStringLiteral("Comment")});
    m_list->setColumnWidth(0, 240);
    m_list->setColumnWidth(1, 200);
    connect(ctx, &Context::dhcpChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void DnsPage::refresh()
{
    m_ctx->loadDhcp();
    const Dnsmasq::Config &c = m_ctx->dhcp;
    m_enabled->setChecked(c.enabled && c.dns);
    m_remote->setChecked(c.allowRemote);
    m_upstream->setText(c.upstream.join(QStringLiteral(", ")));
    m_cache->setValue(c.cacheSize);
    m_domain->setText(c.localDomain);
    QStringList servers;
    for (const QString &line : QString::fromUtf8(Cmd::readFile(QStringLiteral("/etc/resolv.conf"))).split(u'\n'))
        if (line.startsWith(QLatin1String("nameserver")))
            servers << line.section(u' ', 1).trimmed();
    m_system->setText(servers.isEmpty() ? QStringLiteral("(no servers in /etc/resolv.conf)")
                                        : QStringLiteral("%1 (from /etc/resolv.conf, set by NetworkManager)").arg(servers.join(QStringLiteral(", "))));
    const QString state = Dnsmasq::serviceState();
    m_service->setText(QStringLiteral("Service: %1").arg(state.isEmpty() ? QStringLiteral("not set up") : state));
    beginRefill();
    m_list->clear();
    for (int i = 0; i < c.staticDns.size(); ++i) {
        const Dnsmasq::DnsEntry &e = c.staticDns.at(i);
        auto *it = new QTreeWidgetItem(m_list, {e.name, e.address, e.cname ? QStringLiteral("CNAME")
                                                                   : e.address.contains(u':') ? QStringLiteral("AAAA")
                                                                                              : QStringLiteral("A"),
                                                e.comment});
        it->setData(0, IndexRole, i);
        it->setData(0, KeyRole, e.name);
    }
    endRefill();
    setStatus(QStringLiteral("%1 static entries. DHCP clients' names are answered too.").arg(c.staticDns.size()));
}

void DnsPage::apply()
{
    Dnsmasq::Config &c = m_ctx->dhcp;
    c.dns = m_enabled->isChecked();
    c.allowRemote = m_remote->isChecked();
    c.upstream = splitList(m_upstream->text());
    c.cacheSize = m_cache->value();
    c.localDomain = m_domain->text().trimmed();
    // The service runs for DNS, or for a DHCP server.
    bool dhcp = false;
    for (const Dnsmasq::DhcpServer &s : c.servers)
        dhcp |= !s.disabled;
    c.enabled = c.dns || dhcp;
    m_ctx->applyDhcp();
}

void DnsPage::addEntry()
{
    Ui::Form f(QStringLiteral("Static DNS Entry"), this);
    f.line(QStringLiteral("name"), QStringLiteral("Name:"), QString(), QStringLiteral("nas.lan"));
    f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("192.168.88.10, or a name for a CNAME"));
    f.check(QStringLiteral("cname"), QStringLiteral("An alias of another name (CNAME)"));
    f.line(QStringLiteral("comment"), QStringLiteral("Comment:"));
    if (f.exec() != QDialog::Accepted || f.value(QStringLiteral("name")).isEmpty())
        return;
    m_ctx->dhcp.staticDns << Dnsmasq::DnsEntry{f.value(QStringLiteral("name")), f.value(QStringLiteral("address")),
                                               f.isChecked(QStringLiteral("cname")), f.value(QStringLiteral("comment"))};
    if (!m_ctx->dhcp.enabled) {
        m_ctx->dhcp.enabled = true;
        m_ctx->dhcp.dns = true;
    }
    m_ctx->applyDhcp();
}

void DnsPage::removeEntry()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    m_ctx->dhcp.staticDns.removeAt(it->data(0, IndexRole).toInt());
    m_ctx->applyDhcp();
}
