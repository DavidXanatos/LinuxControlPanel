#include "ui/NetworkPages.h"

#include "core/NmCfg.h"
#include "core/SafeMode.h"
#include "ui/Context.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QHostAddress>
#include <QLineEdit>
#include <QMenu>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int KeyRole = Qt::UserRole + 99;
constexpr int DataRole = Qt::UserRole;

/// "Connection 'br0' (5f2e...) successfully added." -> the uuid.
QString addedUuid(const Cmd::Result &r)
{
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("\\(([0-9a-f-]{36})\\)")).match(QString::fromUtf8(r.out));
    return m.hasMatch() ? m.captured(1) : QString();
}

QString network(const QString &cidr)
{
    const auto subnet = QHostAddress::parseSubnet(cidr);
    if (subnet.first.isNull())
        return QString();
    if (subnet.first.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 mask = subnet.second == 0 ? 0 : ~quint32(0) << (32 - subnet.second);
        return QStringLiteral("%1/%2").arg(QHostAddress(subnet.first.toIPv4Address() & mask).toString()).arg(subnet.second);
    }
    Q_IPV6ADDR a = subnet.first.toIPv6Address();
    for (int i = 0; i < 16; ++i) {
        const int bits = qBound(0, subnet.second - i * 8, 8);
        a[i] &= quint8(0xff << (8 - bits));
    }
    return QStringLiteral("%1/%2").arg(QHostAddress(a).toString()).arg(subnet.second);
}

bool needNm(Context *ctx, QWidget *parent)
{
    if (ctx->nmAvailable)
        return true;
    Ui::error(parent, QStringLiteral("NetworkManager"), QStringLiteral("NetworkManager is not running: interfaces made here are kept by it."));
    return false;
}

} // namespace

// ========================================================= InterfacesPage

InterfacesPage::InterfacesPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Interfaces"), parent),
      m_ctx(ctx)
{
    QAction *add = addTool("list-add", QStringLiteral("Add"), [] {});
    auto *menu = new QMenu(this);
    menu->addAction(QStringLiteral("VLAN…"), this, [this] { addVirtual(QStringLiteral("vlan")); });
    menu->addAction(QStringLiteral("Bridge…"), this, [this] { addVirtual(QStringLiteral("bridge")); });
    menu->addAction(QStringLiteral("Bonding…"), this, [this] { addVirtual(QStringLiteral("bond")); });
    menu->addAction(QStringLiteral("Dummy (loopback-like)…"), this, [this] { addVirtual(QStringLiteral("dummy")); });
    menu->addAction(QStringLiteral("WireGuard…"), this, [this] { addVirtual(QStringLiteral("wireguard")); });
    menu->addAction(QStringLiteral("Import WireGuard Configuration…"), this, [this] { addVirtual(QStringLiteral("wireguard-import")); });
    menu->addSeparator();
    menu->addAction(QStringLiteral("Port of a Bridge or Bond…"), this, [this] { addPort(); });
    add->setMenu(menu);
    connect(add, &QAction::triggered, this, [menu, this] { menu->exec(QCursor::pos()); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); }, QStringLiteral("Virtual interfaces only"));
    addTool("dialog-ok-apply", QStringLiteral("Enable"), [this] { setEnabled(true); });
    addTool("dialog-cancel", QStringLiteral("Disable"), [this] { setEnabled(false); });
    addTool("document-properties", QStringLiteral("MTU…"), [this] { editMtu(); });
    addList({QStringLiteral("Name"), QStringLiteral("Type"), QStringLiteral("Status"), QStringLiteral("MTU"), QStringLiteral("MAC Address"),
             QStringLiteral("Port Of / On"), QStringLiteral("Rx Rate"), QStringLiteral("Tx Rate"), QStringLiteral("Rx Total"),
             QStringLiteral("Tx Total"), QStringLiteral("Errors / Drops"), QStringLiteral("NetworkManager Profile")});
    m_list->setColumnWidth(0, 140);
    m_list->setColumnWidth(4, 140);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this] { editMtu(); });
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &InterfacesPage::updateRates);
    connect(ctx, &Context::networkChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void InterfacesPage::onShown()
{
    m_ctx->loadNetwork();
    refresh();
    m_timer->start();
}

void InterfacesPage::onHidden()
{
    m_timer->stop();
}

void InterfacesPage::refresh()
{
    beginRefill();
    m_list->clear();
    for (const Net::Link &l : m_ctx->links) {
        auto *it = new QTreeWidgetItem(m_list);
        it->setText(0, l.name);
        it->setText(1, l.typeText() + (l.vlanId ? QStringLiteral(" %1").arg(l.vlanId) : QString()));
        it->setText(2, !l.up ? QStringLiteral("disabled") : l.running ? QStringLiteral("running") : QStringLiteral("no link"));
        it->setText(3, QString::number(l.mtu));
        it->setText(4, l.mac);
        it->setText(5, !l.master.isEmpty() ? l.master : l.parent);
        it->setText(8, Net::bytes(l.rxBytes));
        it->setText(9, Net::bytes(l.txBytes));
        it->setText(10, QStringLiteral("%1 / %2").arg(l.rxErrors + l.txErrors).arg(l.rxDropped + l.txDropped));
        if (const NmCfg::Connection *c = m_ctx->profileFor(l.name))
            it->setText(11, c->name + (c->active ? QString() : QStringLiteral(" (not active)")));
        it->setData(0, KeyRole, l.name);
        it->setData(0, DataRole, l.kind);
        it->setIcon(0, Ui::icon(l.linkType == QLatin1String("loopback") ? "network-wired"
                                : l.typeText() == QLatin1String("Wireless") ? "network-wireless"
                                : !l.kind.isEmpty()                        ? "network-card"
                                                                           : "network-wired"));
        if (!l.up)
            for (int c = 0; c < 12; ++c)
                it->setForeground(c, m_list->palette().brush(QPalette::Disabled, QPalette::Text));
        else if (!l.running)
            it->setForeground(2, QColor(0xc0, 0x30, 0x30));
    }
    endRefill();
    setStatus(QStringLiteral("%1 interfaces%2").arg(m_ctx->links.size())
                  .arg(m_ctx->nmAvailable ? QString() : QStringLiteral(" — NetworkManager is not running: changes are live only")));
}

void InterfacesPage::updateRates()
{
    const QList<Net::Link> now = Net::links();
    const double secs = m_clock.isValid() ? m_clock.restart() / 1000.0 : 0;
    if (!m_clock.isValid())
        m_clock.start();
    if (now.size() != m_ctx->links.size()) {
        m_ctx->loadNetwork();
        refresh();
    }
    m_ctx->links = now;
    for (const Net::Link &l : now) {
        const auto items = m_list->findItems(l.name, Qt::MatchExactly, 0);
        if (items.isEmpty())
            continue;
        QTreeWidgetItem *it = items.first();
        const auto last = m_last.value(l.name, qMakePair(l.rxBytes, l.txBytes));
        if (secs > 0.2) {
            it->setText(6, Net::rate((l.rxBytes - last.first) * 8 / secs));
            it->setText(7, Net::rate((l.txBytes - last.second) * 8 / secs));
        }
        it->setText(8, Net::bytes(l.rxBytes));
        it->setText(9, Net::bytes(l.txBytes));
        it->setText(2, !l.up ? QStringLiteral("disabled") : l.running ? QStringLiteral("running") : QStringLiteral("no link"));
        m_last.insert(l.name, qMakePair(l.rxBytes, l.txBytes));
    }
}

void InterfacesPage::addVirtual(const QString &kind)
{
    if (!needNm(m_ctx, this))
        return;
    Cmd::Result r;
    if (kind == QLatin1String("wireguard-import")) {
        const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("WireGuard Configuration"), QString(),
                                                          QStringLiteral("WireGuard (*.conf);;All files (*)"));
        if (file.isEmpty())
            return;
        r = Cmd::change("nmcli", {QStringLiteral("connection"), QStringLiteral("import"), QStringLiteral("type"), QStringLiteral("wireguard"),
                                  QStringLiteral("file"), file});
    } else if (kind == QLatin1String("vlan")) {
        Ui::Form f(QStringLiteral("New VLAN"), this);
        QComboBox *parent = f.combo(QStringLiteral("parent"), QStringLiteral("On Interface:"), m_ctx->interfaceNames());
        QSpinBox *id = f.spin(QStringLiteral("id"), QStringLiteral("VLAN ID:"), 10, 1, 4094);
        QLineEdit *name = f.line(QStringLiteral("name"), QStringLiteral("Name:"));
        const auto suggest = [parent, id, name] { name->setText(QStringLiteral("%1.%2").arg(parent->currentText()).arg(id->value())); };
        connect(parent, &QComboBox::currentTextChanged, &f, suggest);
        connect(id, &QSpinBox::valueChanged, &f, suggest);
        suggest();
        f.note(QStringLiteral("Tagged 802.1Q frames on the parent. Give the VLAN an address on IP > Addresses."));
        if (f.exec() != QDialog::Accepted)
            return;
        r = NmCfg::addVlan(f.value(QStringLiteral("name")), f.value(QStringLiteral("parent")), f.number(QStringLiteral("id")));
    } else if (kind == QLatin1String("bridge")) {
        Ui::Form f(QStringLiteral("New Bridge"), this);
        f.line(QStringLiteral("name"), QStringLiteral("Name:"), QStringLiteral("br0"));
        f.check(QStringLiteral("stp"), QStringLiteral("Spanning tree (STP), against loops"), false);
        f.note(QStringLiteral("Add its ports with Add > Port of a Bridge or Bond. An interface that becomes a port loses its own address "
                              "— the bridge has it then."));
        if (f.exec() != QDialog::Accepted)
            return;
        r = NmCfg::addBridge(f.value(QStringLiteral("name")), f.isChecked(QStringLiteral("stp")));
    } else if (kind == QLatin1String("bond")) {
        Ui::Form f(QStringLiteral("New Bonding"), this);
        f.line(QStringLiteral("name"), QStringLiteral("Name:"), QStringLiteral("bond0"));
        f.combo(QStringLiteral("mode"), QStringLiteral("Mode:"),
                {QStringLiteral("active-backup"), QStringLiteral("802.3ad"), QStringLiteral("balance-rr"), QStringLiteral("balance-xor"),
                 QStringLiteral("broadcast"), QStringLiteral("balance-tlb"), QStringLiteral("balance-alb")});
        f.note(QStringLiteral("802.3ad (LACP) needs a switch that does it too; active-backup works with any."));
        if (f.exec() != QDialog::Accepted)
            return;
        r = NmCfg::addBond(f.value(QStringLiteral("name")), f.value(QStringLiteral("mode")));
    } else if (kind == QLatin1String("dummy")) {
        Ui::Form f(QStringLiteral("New Dummy Interface"), this);
        f.line(QStringLiteral("name"), QStringLiteral("Name:"), QStringLiteral("dummy0"));
        f.note(QStringLiteral("An interface without hardware, always up: for an address that does not depend on a cable."));
        if (f.exec() != QDialog::Accepted)
            return;
        r = NmCfg::addDummy(f.value(QStringLiteral("name")));
    } else if (kind == QLatin1String("wireguard")) {
        Ui::Form f(QStringLiteral("New WireGuard Interface"), this);
        f.line(QStringLiteral("name"), QStringLiteral("Name:"), QStringLiteral("wg0"));
        f.spin(QStringLiteral("port"), QStringLiteral("Listen Port:"), 51820, 0, 65535);
        f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("10.10.0.1/24"));
        QString key;
        if (Cmd::has("wg"))
            key = QString::fromUtf8(Cmd::read("wg", {QStringLiteral("genkey")}).out).trimmed();
        f.line(QStringLiteral("key"), QStringLiteral("Private Key:"), key,
               key.isEmpty() ? QStringLiteral("base64; wg genkey makes one (package wireguard-tools)") : QString());
        f.note(QStringLiteral("Peers: import a configuration with peers instead (Add > Import WireGuard Configuration), or add them in "
                              "Network Settings / nm-connection-editor."));
        if (f.exec() != QDialog::Accepted)
            return;
        r = NmCfg::addWireGuard(f.value(QStringLiteral("name")), f.value(QStringLiteral("key")), f.number(QStringLiteral("port")),
                                f.value(QStringLiteral("address")));
    }
    if (!m_ctx->check(r, QStringLiteral("New interface")))
        return;
    const QString uuid = addedUuid(r);
    if (!uuid.isEmpty())
        SafeMode::instance()->addUndo(QStringLiteral("nmcli"), {QStringLiteral("connection"), QStringLiteral("delete"), QStringLiteral("uuid"), uuid});
    SafeMode::instance()->changed();
    m_ctx->loadNetwork();
    refresh();
}

void InterfacesPage::addPort()
{
    if (!needNm(m_ctx, this))
        return;
    QStringList masters, ports;
    for (const Net::Link &l : m_ctx->links) {
        if (l.kind == QLatin1String("bridge") || l.kind == QLatin1String("bond"))
            masters << l.name;
        else if (l.linkType == QLatin1String("ether") && l.master.isEmpty())
            ports << l.name;
    }
    if (masters.isEmpty()) {
        Ui::error(this, QStringLiteral("Port"), QStringLiteral("Make a bridge or a bond first (Add > Bridge, Add > Bonding)."));
        return;
    }
    Ui::Form f(QStringLiteral("Port of a Bridge or Bond"), this);
    f.combo(QStringLiteral("master"), QStringLiteral("Bridge / Bond:"), masters);
    f.combo(QStringLiteral("port"), QStringLiteral("Interface:"), ports, QString(), true);
    f.note(QStringLiteral("The interface's own profile steps back while it is a port: its address goes away. If you reach this machine "
                          "through it, give the bridge an address first — or use Safe Mode."));
    if (f.exec() != QDialog::Accepted)
        return;
    const QString master = f.value(QStringLiteral("master"));
    QString type = QStringLiteral("bridge");
    for (const Net::Link &l : m_ctx->links)
        if (l.name == master)
            type = l.kind;
    const Cmd::Result r = NmCfg::addPort(master, type, f.value(QStringLiteral("port")));
    if (!m_ctx->check(r, QStringLiteral("Port")))
        return;
    const QString uuid = addedUuid(r);
    if (!uuid.isEmpty())
        SafeMode::instance()->addUndo(QStringLiteral("nmcli"), {QStringLiteral("connection"), QStringLiteral("delete"), QStringLiteral("uuid"), uuid});
    if (!uuid.isEmpty())
        NmCfg::up(uuid);
    SafeMode::instance()->changed();
    m_ctx->loadNetwork();
    refresh();
}

void InterfacesPage::setEnabled(bool up)
{
    for (QTreeWidgetItem *it : selected()) {
        const QString name = it->text(0);
        const NmCfg::Connection *c = m_ctx->nmAvailable ? m_ctx->profileFor(name) : nullptr;
        if (c) {
            const QString uuid = c->uuid;
            m_ctx->change([uuid, up] { return up ? NmCfg::up(uuid) : NmCfg::down(uuid); }, QStringLiteral("Interface %1").arg(name),
                          QStringLiteral("nmcli"), {QStringLiteral("connection"), up ? QStringLiteral("down") : QStringLiteral("up"),
                                                    QStringLiteral("uuid"), uuid});
        } else {
            m_ctx->change([name, up] { return Net::setLinkUp(name, up); }, QStringLiteral("Interface %1").arg(name), QStringLiteral("ip"),
                          {QStringLiteral("link"), QStringLiteral("set"), name, up ? QStringLiteral("down") : QStringLiteral("up")});
        }
    }
    refresh();
}

void InterfacesPage::remove()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString name = it->text(0), kind = it->data(0, DataRole).toString();
    if (kind.isEmpty()) {
        Ui::error(this, QStringLiteral("Remove"), QStringLiteral("%1 is hardware; disable it instead.").arg(name));
        return;
    }
    if (!Ui::confirm(this, QStringLiteral("Remove"), QStringLiteral("Remove the interface %1?").arg(name), QStringLiteral("Remove")))
        return;
    if (const NmCfg::Connection *c = m_ctx->nmAvailable ? m_ctx->profileFor(name) : nullptr) {
        const QString uuid = c->uuid;
        m_ctx->change([uuid] { return NmCfg::remove(uuid); }, QStringLiteral("Remove %1").arg(name));
    } else {
        m_ctx->change([name] { return Cmd::change("ip", {QStringLiteral("link"), QStringLiteral("delete"), name}); },
                      QStringLiteral("Remove %1").arg(name));
    }
    refresh();
}

void InterfacesPage::editMtu()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString name = it->text(0);
    const int old = it->text(3).toInt();
    const NmCfg::Connection *c = m_ctx->nmAvailable ? m_ctx->profileFor(name) : nullptr;
    const bool ethernet = c && c->type == QLatin1String("802-3-ethernet");
    Ui::Form f(QStringLiteral("MTU of %1").arg(name), this);
    f.spin(QStringLiteral("mtu"), QStringLiteral("MTU:"), old, 68, 65535);
    f.note(ethernet ? QStringLiteral("Kept in the NetworkManager profile %1.").arg(c->name)
                    : QStringLiteral("Set live; it is not kept after a restart of the interface."));
    if (f.exec() != QDialog::Accepted || f.number(QStringLiteral("mtu")) == old)
        return;
    const int mtu = f.number(QStringLiteral("mtu"));
    if (ethernet) {
        const NmCfg::Connection conn = *c;
        const QString oldValue = QString::number(old);
        m_ctx->change([conn, mtu] {
            Cmd::Result r = NmCfg::modify(conn.uuid, {QStringLiteral("802-3-ethernet.mtu"), QString::number(mtu)});
            if (r.ok() && conn.active)
                r = NmCfg::reapply(conn.device);
            return r;
        }, QStringLiteral("MTU"), QStringLiteral("nmcli"),
                      {QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), conn.uuid, QStringLiteral("802-3-ethernet.mtu"), oldValue});
    } else {
        m_ctx->change([name, mtu] { return Net::setMtu(name, mtu); }, QStringLiteral("MTU"), QStringLiteral("ip"),
                      {QStringLiteral("link"), QStringLiteral("set"), name, QStringLiteral("mtu"), QString::number(old)});
    }
    refresh();
}

// ========================================================== AddressesPage

AddressesPage::AddressesPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Addresses"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add"), [this] { add(); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); });
    addList({QStringLiteral("Address"), QStringLiteral("Network"), QStringLiteral("Interface"), QStringLiteral("Family"),
             QStringLiteral("Kind"), QStringLiteral("NetworkManager Profile")});
    m_list->setColumnWidth(0, 230);
    m_list->setColumnWidth(1, 200);
    connect(ctx, &Context::networkChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void AddressesPage::refresh()
{
    beginRefill();
    m_list->clear();
    for (const Net::Address &a : Net::addresses()) {
        const NmCfg::Connection *c = m_ctx->profileFor(a.interface);
        const bool inProfile = c && (c->ipv4Addresses.contains(a.address) || c->ipv6Addresses.contains(a.address));
        QString kind = a.dynamic ? QStringLiteral("dynamic (DHCP / autoconf)")
                       : inProfile ? QStringLiteral("static, kept by NetworkManager")
                       : a.scope == QLatin1String("link") ? QStringLiteral("link-local")
                       : a.scope == QLatin1String("host") ? QStringLiteral("this machine")
                                                          : QStringLiteral("live only");
        auto *it = new QTreeWidgetItem(m_list, {a.address, network(a.address), a.interface, a.family == QLatin1String("inet6") ? QStringLiteral("IPv6") : QStringLiteral("IPv4"),
                                                kind, c ? c->name : QString()});
        it->setData(0, KeyRole, a.interface + u' ' + a.address);
        it->setData(0, DataRole, inProfile ? 1 : a.dynamic ? 2 : 0);
        if (a.dynamic)
            for (int col = 0; col < 6; ++col)
                it->setForeground(col, m_list->palette().brush(QPalette::Disabled, QPalette::Text));
    }
    endRefill();
    setStatus(QStringLiteral("%1 addresses").arg(m_list->topLevelItemCount()));
}

void AddressesPage::add()
{
    Ui::Form f(QStringLiteral("New Address"), this);
    QComboBox *iface = f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), m_ctx->interfaceNames());
    f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("192.168.88.1/24 or fd00::1/64"));
    QCheckBox *keep = f.check(QStringLiteral("keep"), QStringLiteral("Keep it (in the interface's NetworkManager profile)"), true);
    const auto update = [this, iface, keep] {
        const NmCfg::Connection *c = m_ctx->profileFor(iface->currentText());
        keep->setEnabled(c != nullptr);
        keep->setChecked(c != nullptr);
        keep->setText(c ? QStringLiteral("Keep it (in the NetworkManager profile \"%1\")").arg(c->name)
                        : QStringLiteral("Keep it (this interface has no NetworkManager profile: live only)"));
    };
    connect(iface, &QComboBox::currentTextChanged, &f, update);
    update();
    f.setValidator([&f] {
        const QString a = f.value(QStringLiteral("address"));
        const auto subnet = QHostAddress::parseSubnet(a);
        if (subnet.first.isNull() || !a.contains(u'/'))
            return QStringLiteral("An address with its prefix length, as 192.168.88.1/24.");
        return QString();
    });
    if (f.exec() != QDialog::Accepted)
        return;
    const QString name = f.value(QStringLiteral("iface")), address = f.value(QStringLiteral("address"));
    const NmCfg::Connection *c = m_ctx->profileFor(name);
    if (keep->isChecked() && c) {
        m_ctx->changeProfile(*c, address.contains(u':') ? QStringLiteral("ipv6.addresses") : QStringLiteral("ipv4.addresses"), address, true);
    } else {
        m_ctx->change([name, address] { return Net::addAddress(name, address); }, QStringLiteral("New address"), QStringLiteral("ip"),
                      {QStringLiteral("addr"), QStringLiteral("del"), address, QStringLiteral("dev"), name});
    }
    refresh();
}

void AddressesPage::remove()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString address = it->text(0), name = it->text(2);
    const int kind = it->data(0, DataRole).toInt();
    if (kind == 2) {
        Ui::error(this, QStringLiteral("Remove"), QStringLiteral("This address comes from DHCP or autoconfiguration. Turn that off on "
                                                                 "IP > DHCP Client, or in the profile's IPv6 settings."));
        return;
    }
    if (!Ui::confirm(this, QStringLiteral("Remove"), QStringLiteral("Remove %1 from %2?").arg(address, name), QStringLiteral("Remove")))
        return;
    const NmCfg::Connection *c = m_ctx->profileFor(name);
    if (kind == 1 && c) {
        m_ctx->changeProfile(*c, address.contains(u':') ? QStringLiteral("ipv6.addresses") : QStringLiteral("ipv4.addresses"), address, false);
    } else {
        m_ctx->change([name, address] { return Net::deleteAddress(name, address); }, QStringLiteral("Remove address"), QStringLiteral("ip"),
                      {QStringLiteral("addr"), QStringLiteral("add"), address, QStringLiteral("dev"), name});
    }
    refresh();
}

// ============================================================= RoutesPage

RoutesPage::RoutesPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Routes"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add"), [this] { m_tabs->currentIndex() == 0 ? add() : addRule(); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { m_tabs->currentIndex() == 0 ? remove() : removeRule(); });
    addList({QStringLiteral("Dst. Address"), QStringLiteral("Gateway"), QStringLiteral("Interface"), QStringLiteral("Metric"),
             QStringLiteral("Table"), QStringLiteral("Type"), QStringLiteral("From"), QStringLiteral("Pref. Source"), QStringLiteral("Kind")});
    m_list->setColumnWidth(0, 200);
    m_list->setColumnWidth(1, 160);
    m_layout->removeWidget(m_list);
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(m_list, QStringLiteral("Routes"));
    m_rules = Ui::makeTree({QStringLiteral("Priority"), QStringLiteral("From"), QStringLiteral("To"), QStringLiteral("In. Interface"),
                            QStringLiteral("Out. Interface"), QStringLiteral("Mark"), QStringLiteral("Lookup Table / Action"), QStringLiteral("Family")},
                           m_tabs);
    m_tabs->addTab(m_rules, QStringLiteral("Policy Rules"));
    m_layout->insertWidget(1, m_tabs, 1);
    connect(ctx, &Context::networkChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void RoutesPage::refresh()
{
    m_routes = Net::routes();
    beginRefill();
    m_list->clear();
    for (int i = 0; i < m_routes.size(); ++i) {
        const Net::Route &r = m_routes.at(i);
        const NmCfg::Connection *c = m_ctx->profileFor(r.interface);
        const QString dst = r.destination == QLatin1String("default") ? (r.family == QLatin1String("inet6") ? QStringLiteral("::/0") : QStringLiteral("0.0.0.0/0"))
                                                                       : r.destination;
        bool inProfile = false;
        if (c)
            for (const QString &s : r.family == QLatin1String("inet6") ? c->ipv6Routes : c->ipv4Routes)
                inProfile |= s.section(u' ', 0, 0) == dst || s.section(u' ', 0, 0) == r.destination;
        const QString kind = r.protocol == QLatin1String("kernel")                                  ? QStringLiteral("connected")
                             : r.protocol == QLatin1String("dhcp") || r.protocol == QLatin1String("ra") ? QStringLiteral("dynamic (%1)").arg(r.protocol)
                             : inProfile                                                               ? QStringLiteral("static, kept by NetworkManager")
                             : r.protocol == QLatin1String("static") && c                              ? QStringLiteral("static (NetworkManager: gateway)")
                                                                                                       : QStringLiteral("live only (%1)").arg(r.protocol);
        auto *it = new QTreeWidgetItem(m_list, {dst, r.gateway, r.interface, QString::number(r.metric), r.table, r.type, r.protocol, r.source, kind});
        it->setData(0, DataRole, i);
        it->setData(0, Qt::UserRole + 1, inProfile);
        it->setData(0, KeyRole, QStringLiteral("%1 %2 %3 %4").arg(dst, r.gateway, r.interface, r.table));
        if (!r.active())
            it->setForeground(5, QColor(0xc0, 0x30, 0x30));
    }
    endRefill();
    m_list->setColumnHidden(6, true);
    m_policy = Net::policyRules();
    m_rules->clear();
    for (int i = 0; i < m_policy.size(); ++i) {
        const Net::PolicyRule &p = m_policy.at(i);
        auto *it = new QTreeWidgetItem(m_rules, {QString::number(p.priority), p.from.isEmpty() ? QStringLiteral("all") : p.from, p.to, p.iif,
                                                 p.oif, p.fwmark, p.table.isEmpty() ? p.action : p.table,
                                                 p.family == QLatin1String("inet6") ? QStringLiteral("IPv6") : QStringLiteral("IPv4")});
        it->setData(0, DataRole, i);
    }
    setStatus(QStringLiteral("%1 routes, %2 policy rules").arg(m_routes.size()).arg(m_policy.size()));
}

void RoutesPage::add()
{
    Ui::Form f(QStringLiteral("New Route"), this);
    f.line(QStringLiteral("dst"), QStringLiteral("Dst. Address:"), QStringLiteral("0.0.0.0/0"), QStringLiteral("10.20.0.0/16, ::/0"));
    f.line(QStringLiteral("gw"), QStringLiteral("Gateway:"), QString(), QStringLiteral("192.168.88.254 (empty: directly on the interface)"));
    QStringList ifs{QString()};
    ifs << m_ctx->interfaceNames();
    QComboBox *iface = f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), ifs);
    f.spin(QStringLiteral("metric"), QStringLiteral("Distance (metric):"), 0, 0, 1000000);
    f.line(QStringLiteral("table"), QStringLiteral("Routing Table:"), QStringLiteral("main"), QStringLiteral("main, or a number for policy routing"));
    f.combo(QStringLiteral("type"), QStringLiteral("Type:"),
            {QStringLiteral("unicast"), QStringLiteral("blackhole"), QStringLiteral("unreachable"), QStringLiteral("prohibit")});
    QCheckBox *keep = f.check(QStringLiteral("keep"), QStringLiteral("Keep it (in the interface's NetworkManager profile)"), true);
    const auto update = [this, iface, keep] {
        const NmCfg::Connection *c = iface->currentText().isEmpty() ? nullptr : m_ctx->profileFor(iface->currentText());
        keep->setEnabled(c != nullptr);
        keep->setChecked(c != nullptr);
    };
    connect(iface, &QComboBox::currentTextChanged, &f, update);
    update();
    f.note(QStringLiteral("blackhole drops silently, unreachable and prohibit answer with an ICMP error."));
    if (f.exec() != QDialog::Accepted)
        return;
    Net::Route r;
    r.destination = f.value(QStringLiteral("dst"));
    r.family = r.destination.contains(u':') || f.value(QStringLiteral("gw")).contains(u':') ? QStringLiteral("inet6") : QStringLiteral("inet");
    r.gateway = f.value(QStringLiteral("gw"));
    r.interface = f.value(QStringLiteral("iface"));
    r.metric = f.number(QStringLiteral("metric"));
    r.table = f.value(QStringLiteral("table"));
    r.type = f.value(QStringLiteral("type"));
    const NmCfg::Connection *c = r.interface.isEmpty() ? nullptr : m_ctx->profileFor(r.interface);
    if (keep->isChecked() && c) {
        // NetworkManager's form: "dst [gateway] [metric] [attr=value]".
        QStringList s{r.destination == QLatin1String("default") ? QStringLiteral("0.0.0.0/0") : r.destination};
        if (!r.gateway.isEmpty())
            s << r.gateway;
        if (r.metric > 0)
            s << QString::number(r.metric);
        if (!r.table.isEmpty() && r.table != QLatin1String("main"))
            s << QStringLiteral("table=%1").arg(r.table);
        if (r.type != QLatin1String("unicast"))
            s << QStringLiteral("type=%1").arg(r.type);
        m_ctx->changeProfile(*c, r.family == QLatin1String("inet6") ? QStringLiteral("ipv6.routes") : QStringLiteral("ipv4.routes"), s.join(u' '), true);
    } else {
        QStringList undo{r.family == QLatin1String("inet6") ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("route"), QStringLiteral("del")};
        undo << Net::routeArgs(r);
        m_ctx->change([r] { return Net::addRoute(r); }, QStringLiteral("New route"), QStringLiteral("ip"), undo);
    }
    refresh();
}

void RoutesPage::remove()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const Net::Route r = m_routes.value(it->data(0, DataRole).toInt());
    if (r.protocol == QLatin1String("kernel")) {
        Ui::error(this, QStringLiteral("Remove"), QStringLiteral("This route comes with an address on %1; remove the address instead.").arg(r.interface));
        return;
    }
    if (!Ui::confirm(this, QStringLiteral("Remove"), QStringLiteral("Remove the route to %1?").arg(it->text(0)), QStringLiteral("Remove")))
        return;
    const NmCfg::Connection *c = m_ctx->profileFor(r.interface);
    if (it->data(0, Qt::UserRole + 1).toBool() && c) {
        const QStringList routes = r.family == QLatin1String("inet6") ? c->ipv6Routes : c->ipv4Routes;
        for (const QString &s : routes) {
            if (s.section(u' ', 0, 0) == it->text(0) || s.section(u' ', 0, 0) == r.destination) {
                m_ctx->changeProfile(*c, r.family == QLatin1String("inet6") ? QStringLiteral("ipv6.routes") : QStringLiteral("ipv4.routes"), s, false);
                break;
            }
        }
    } else {
        QStringList undo{r.family == QLatin1String("inet6") ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("route"), QStringLiteral("add")};
        undo << Net::routeArgs(r);
        m_ctx->change([r] { return Net::deleteRoute(r); }, QStringLiteral("Remove route"), QStringLiteral("ip"), undo);
    }
    refresh();
}

void RoutesPage::addRule()
{
    Ui::Form f(QStringLiteral("New Policy Rule"), this);
    f.spin(QStringLiteral("prio"), QStringLiteral("Priority:"), 1000, 1, 32765);
    f.line(QStringLiteral("from"), QStringLiteral("From:"), QString(), QStringLiteral("192.168.10.0/24 (empty: all)"));
    f.line(QStringLiteral("to"), QStringLiteral("To:"));
    QStringList ifs{QString()};
    ifs << m_ctx->interfaceNames();
    f.combo(QStringLiteral("iif"), QStringLiteral("In. Interface:"), ifs);
    f.line(QStringLiteral("mark"), QStringLiteral("Packet Mark:"), QString(), QStringLiteral("0x1 (set by a Mangle rule)"));
    f.line(QStringLiteral("table"), QStringLiteral("Lookup Table:"), QStringLiteral("100"));
    f.note(QStringLiteral("Packets that match look up their route in that table (add its routes with Routing Table = the number). "
                          "Set live."));
    if (f.exec() != QDialog::Accepted)
        return;
    QStringList sel{QStringLiteral("priority"), f.value(QStringLiteral("prio"))};
    if (!f.value(QStringLiteral("from")).isEmpty())
        sel << QStringLiteral("from") << f.value(QStringLiteral("from"));
    if (!f.value(QStringLiteral("to")).isEmpty())
        sel << QStringLiteral("to") << f.value(QStringLiteral("to"));
    if (!f.value(QStringLiteral("iif")).isEmpty())
        sel << QStringLiteral("iif") << f.value(QStringLiteral("iif"));
    if (!f.value(QStringLiteral("mark")).isEmpty())
        sel << QStringLiteral("fwmark") << f.value(QStringLiteral("mark"));
    sel << QStringLiteral("table") << f.value(QStringLiteral("table"));
    const bool v6 = f.value(QStringLiteral("from")).contains(u':') || f.value(QStringLiteral("to")).contains(u':');
    QStringList add{v6 ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("rule"), QStringLiteral("add")};
    add << sel;
    QStringList del{v6 ? QStringLiteral("-6") : QStringLiteral("-4"), QStringLiteral("rule"), QStringLiteral("del")};
    del << sel;
    m_ctx->change([add] { return Cmd::change("ip", add); }, QStringLiteral("New policy rule"), QStringLiteral("ip"), del);
    refresh();
}

void RoutesPage::removeRule()
{
    QTreeWidgetItem *it = m_rules->currentItem();
    if (!it)
        return;
    const Net::PolicyRule p = m_policy.value(it->data(0, DataRole).toInt());
    if (p.priority == 0 || p.priority == 32766 || p.priority == 32767) {
        Ui::error(this, QStringLiteral("Remove"), QStringLiteral("The kernel's own rules (local, main, default) stay."));
        return;
    }
    QStringList sel{QStringLiteral("priority"), QString::number(p.priority)};
    if (!p.from.isEmpty() && p.from != QLatin1String("all"))
        sel << QStringLiteral("from") << p.from;
    if (!p.to.isEmpty())
        sel << QStringLiteral("to") << p.to;
    if (!p.iif.isEmpty())
        sel << QStringLiteral("iif") << p.iif;
    if (!p.fwmark.isEmpty())
        sel << QStringLiteral("fwmark") << p.fwmark;
    if (!p.table.isEmpty())
        sel << QStringLiteral("table") << p.table;
    const QString fam = p.family == QLatin1String("inet6") ? QStringLiteral("-6") : QStringLiteral("-4");
    QStringList del{fam, QStringLiteral("rule"), QStringLiteral("del")};
    del << sel;
    QStringList add{fam, QStringLiteral("rule"), QStringLiteral("add")};
    add << sel;
    m_ctx->change([del] { return Cmd::change("ip", del); }, QStringLiteral("Remove policy rule"), QStringLiteral("ip"), add);
    refresh();
}

// ========================================================== NeighborsPage

NeighborsPage::NeighborsPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("ARP / Neighbors"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Add Static"), [this] { add(); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); });
    addTool("view-refresh", QStringLiteral("Refresh"), [this] { refresh(); });
    addList({QStringLiteral("Address"), QStringLiteral("MAC Address"), QStringLiteral("Interface"), QStringLiteral("State")});
    m_list->setColumnWidth(0, 240);
    m_list->setColumnWidth(1, 160);
}

void NeighborsPage::refresh()
{
    beginRefill();
    m_list->clear();
    for (const Net::Neighbor &n : Net::neighbors()) {
        auto *it = new QTreeWidgetItem(m_list, {n.address, n.mac, n.interface, n.state});
        it->setData(0, KeyRole, n.interface + u' ' + n.address);
        if (n.state.contains(QLatin1String("FAILED")))
            it->setForeground(3, QColor(0xc0, 0x30, 0x30));
    }
    endRefill();
    setStatus(QStringLiteral("%1 neighbours. Static entries are live only: they are gone after a reboot.").arg(m_list->topLevelItemCount()));
}

void NeighborsPage::add()
{
    Ui::Form f(QStringLiteral("Static ARP / Neighbor Entry"), this);
    f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), m_ctx->interfaceNames());
    f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("192.168.88.20"));
    f.line(QStringLiteral("mac"), QStringLiteral("MAC Address:"), QString(), QStringLiteral("aa:bb:cc:dd:ee:ff"));
    f.setValidator([&f] {
        if (!QRegularExpression(QStringLiteral("^([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}$")).match(f.value(QStringLiteral("mac"))).hasMatch())
            return QStringLiteral("A MAC address as aa:bb:cc:dd:ee:ff.");
        if (QHostAddress(f.value(QStringLiteral("address"))).isNull())
            return QStringLiteral("An IP address.");
        return QString();
    });
    if (f.exec() != QDialog::Accepted)
        return;
    const QString iface = f.value(QStringLiteral("iface")), address = f.value(QStringLiteral("address")), mac = f.value(QStringLiteral("mac"));
    m_ctx->change([iface, address, mac] { return Net::addNeighbor(iface, address, mac); }, QStringLiteral("Static entry"), QStringLiteral("ip"),
                  {QStringLiteral("neigh"), QStringLiteral("del"), address, QStringLiteral("dev"), iface});
    refresh();
}

void NeighborsPage::remove()
{
    for (QTreeWidgetItem *it : selected()) {
        const QString address = it->text(0), iface = it->text(2), mac = it->text(1);
        const bool permanent = it->text(3).contains(QLatin1String("PERMANENT"));
        QStringList undo;
        if (permanent && !mac.isEmpty())
            undo = QStringList{QStringLiteral("neigh"), QStringLiteral("replace"), address, QStringLiteral("lladdr"), mac, QStringLiteral("dev"), iface,
                               QStringLiteral("nud"), QStringLiteral("permanent")};
        m_ctx->change([iface, address] { return Net::deleteNeighbor(iface, address); }, QStringLiteral("Remove entry"),
                      undo.isEmpty() ? QString() : QStringLiteral("ip"), undo);
    }
    refresh();
}

// ========================================================= IpSettingsPage

IpSettingsPage::IpSettingsPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("IP Settings"), parent),
      m_ctx(ctx)
{
    addTool("document-properties", QStringLiteral("Change…"), [this] { edit(); });
    m_persist = new QCheckBox(QStringLiteral("Keep after a reboot"), this);
    m_persist->setChecked(true);
    m_persist->setToolTip(QStringLiteral("In %1").arg(Net::sysctlFile()));
    m_bar->addWidget(m_persist);
    addList({QStringLiteral("Setting"), QStringLiteral("Value"), QStringLiteral("Key"), QStringLiteral("What It Does")});
    m_list->setColumnWidth(0, 260);
    m_list->setColumnWidth(1, 70);
    m_list->setColumnWidth(2, 260);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this] { edit(); });
}

void IpSettingsPage::refresh()
{
    beginRefill();
    m_list->clear();
    for (const Net::Setting &s : Net::settings()) {
        const QString v = Net::sysctl(s.key);
        auto *it = new QTreeWidgetItem(m_list, {s.title, v.isEmpty() ? QStringLiteral("—") : v, s.key, s.description});
        it->setToolTip(3, s.description);
        it->setData(0, KeyRole, s.key);
    }
    endRefill();
    setStatus(QStringLiteral("Saved settings are in %1").arg(Net::sysctlFile()));
}

void IpSettingsPage::edit()
{
    QTreeWidgetItem *it = current();
    if (!it || it->text(1) == QLatin1String("—"))
        return;
    const QString key = it->text(2), old = it->text(1);
    Ui::Form f(it->text(0), this);
    f.line(QStringLiteral("value"), key + u':', old);
    f.note(it->text(3));
    if (f.exec() != QDialog::Accepted || f.value(QStringLiteral("value")) == old)
        return;
    const QString value = f.value(QStringLiteral("value"));
    const bool persist = m_persist->isChecked();
    if (persist)
        SafeMode::instance()->backupFile(Net::sysctlFile());
    m_ctx->change([key, value, persist] { return Net::setSysctl(key, value, persist); }, it->text(0), QStringLiteral("sysctl"),
                  {QStringLiteral("-w"), QStringLiteral("%1=%2").arg(key, old)});
    refresh();
}

// ============================================================= QueuesPage

QueuesPage::QueuesPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Queues"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("Limit…"), [this] { setLimit(); }, QStringLiteral("A bandwidth limit for what an interface sends"));
    addTool("list-remove", QStringLiteral("Remove Limit"), [this] { removeLimit(); });
    addTool("view-refresh", QStringLiteral("Refresh"), [this] { refresh(); });
    addList({QStringLiteral("Interface"), QStringLiteral("Queue"), QStringLiteral("Limit"), QStringLiteral("Sent"), QStringLiteral("Packets"),
             QStringLiteral("Dropped"), QStringLiteral("Kept")});
}

void QueuesPage::refresh()
{
    const QList<Net::QueueLimit> limits = Net::queueLimits();
    beginRefill();
    m_list->clear();
    for (const Net::Qdisc &q : Net::qdiscs()) {
        if (q.parent != QLatin1String("root"))
            continue;
        bool kept = false;
        for (const Net::QueueLimit &l : limits)
            kept |= l.interface == q.interface;
        auto *it = new QTreeWidgetItem(m_list, {q.interface, q.kind, q.rate, Net::bytes(q.bytes), QString::number(q.packets),
                                                QString::number(q.drops), kept ? QStringLiteral("at boot") : QString()});
        it->setData(0, KeyRole, q.interface);
    }
    endRefill();
    setStatus(QStringLiteral("The queue of each interface: what it sends, in what order, how fast. cake with a limit just under the line's "
                             "speed keeps the line responsive under load."));
}

void QueuesPage::setLimit()
{
    Ui::Form f(QStringLiteral("Bandwidth Limit"), this);
    f.combo(QStringLiteral("iface"), QStringLiteral("Interface:"), m_ctx->interfaceNames(), current() ? current()->text(0) : QString());
    f.combo(QStringLiteral("kind"), QStringLiteral("Queue:"), {QStringLiteral("cake"), QStringLiteral("tbf"), QStringLiteral("fq_codel")});
    f.line(QStringLiteral("bw"), QStringLiteral("Limit:"), QString(), QStringLiteral("e.g. 50mbit, 900kbit (cake: empty = no limit)"));
    f.check(QStringLiteral("keep"), QStringLiteral("Set it again at boot"), true);
    f.note(QStringLiteral("Limits what goes out of the interface. To limit downloads of a LAN, limit the LAN interface."));
    if (f.exec() != QDialog::Accepted)
        return;
    Net::QueueLimit q{f.value(QStringLiteral("iface")), f.value(QStringLiteral("kind")), f.value(QStringLiteral("bw"))};
    if (q.kind == QLatin1String("tbf") && q.bandwidth.isEmpty()) {
        Ui::error(this, QStringLiteral("Queues"), QStringLiteral("tbf needs a limit."));
        return;
    }
    const QString iface = q.interface;
    m_ctx->change([q] { return Cmd::change("tc", Net::tcArgs(q)); }, QStringLiteral("Queue"), QStringLiteral("tc"),
                  {QStringLiteral("qdisc"), QStringLiteral("del"), QStringLiteral("dev"), iface, QStringLiteral("root")});
    if (f.isChecked(QStringLiteral("keep"))) {
        QList<Net::QueueLimit> limits = Net::queueLimits();
        for (int i = 0; i < limits.size(); ++i)
            if (limits.at(i).interface == iface)
                limits.removeAt(i--);
        limits << q;
        SafeMode::instance()->backupFile(Net::queuesFile());
        SafeMode::instance()->backupFile(Net::queuesScript());
        QString error;
        if (!Net::saveQueueLimits(limits, &error))
            Ui::error(this, QStringLiteral("Queues"), error);
    }
    refresh();
}

void QueuesPage::removeLimit()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const QString iface = it->text(0);
    m_ctx->change([iface] { return Cmd::change("tc", {QStringLiteral("qdisc"), QStringLiteral("del"), QStringLiteral("dev"), iface, QStringLiteral("root")}); },
                  QStringLiteral("Queue"));
    QList<Net::QueueLimit> limits = Net::queueLimits();
    bool changed = false;
    for (int i = 0; i < limits.size(); ++i)
        if (limits.at(i).interface == iface) {
            limits.removeAt(i--);
            changed = true;
        }
    if (changed) {
        SafeMode::instance()->backupFile(Net::queuesFile());
        SafeMode::instance()->backupFile(Net::queuesScript());
        QString error;
        Net::saveQueueLimits(limits, &error);
    }
    refresh();
}
