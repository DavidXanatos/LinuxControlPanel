#include "ui/ConnectionDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

const QRegularExpression &listSplit()
{
    static const QRegularExpression re(QStringLiteral("[,;\\s]+"));
    return re;
}

QStringList splitList(const QString &text)
{
    return text.split(listSplit(), Qt::SkipEmptyParts);
}

QString yesNo(bool b)
{
    return b ? QStringLiteral("yes") : QStringLiteral("no");
}

/// nmcli's list values ("a/24, b/24" or "a/24,b/24") in one spelling.
QString normalizedList(const QString &v)
{
    return splitList(v).join(u',');
}

int maskToPrefix(const QHostAddress &mask, bool *ok)
{
    const quint32 m = mask.toIPv4Address();
    int prefix = 0;
    while (prefix < 32 && (m & (0x80000000u >> prefix)))
        ++prefix;
    // A mask is ones then zeros, nothing else.
    *ok = prefix == 32 || (m << prefix) == 0;
    return prefix;
}

} // namespace

QString ConnectionDialog::normalizeAddress(const QString &text, bool ipv6, QString *error)
{
    const QString t = text.simplified();
    QString addr = t, prefix;
    if (t.contains(u'/')) {
        addr = t.section(u'/', 0, 0);
        prefix = t.section(u'/', 1);
    } else if (t.contains(u' ')) {
        addr = t.section(u' ', 0, 0);
        const QHostAddress mask(t.section(u' ', 1));
        bool ok = false;
        const int p = mask.protocol() == QAbstractSocket::IPv4Protocol ? maskToPrefix(mask, &ok) : -1;
        if (ipv6 || !ok || p == 0) {
            *error = QStringLiteral("\"%1\": the subnet mask is not valid").arg(t);
            return QString();
        }
        prefix = QString::number(p);
    }
    const QHostAddress a(addr);
    const auto family = ipv6 ? QAbstractSocket::IPv6Protocol : QAbstractSocket::IPv4Protocol;
    if (a.protocol() != family) {
        *error = QStringLiteral("\"%1\" is not an %2 address").arg(t, ipv6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4"));
        return QString();
    }
    if (prefix.isEmpty()) {
        *error = QStringLiteral("\"%1\": give the network size, as %2/%3 or with a subnet mask")
                     .arg(t, addr, ipv6 ? QStringLiteral("64") : QStringLiteral("24"));
        return QString();
    }
    bool ok = false;
    const int p = prefix.toInt(&ok);
    if (!ok || p < 1 || p > (ipv6 ? 128 : 32)) {
        *error = QStringLiteral("\"%1\": the prefix length must be 1 to %2").arg(t).arg(ipv6 ? 128 : 32);
        return QString();
    }
    return a.toString() + u'/' + QString::number(p);
}

ConnectionDialog::ConnectionDialog(const QMap<QString, QString> &settings, const QStringList &adapters, QWidget *parent)
    : QDialog(parent),
      m_settings(settings)
{
    setWindowTitle(QStringLiteral("%1 Properties").arg(settings.value(QStringLiteral("connection.id"))));
    m_ethernet = settings.value(QStringLiteral("connection.type")) == QLatin1String("802-3-ethernet");

    // General
    auto *general = new QWidget(this);
    auto *gForm = new QFormLayout(general);
    m_name = new QLineEdit(settings.value(QStringLiteral("connection.id")), general);
    gForm->addRow(QStringLiteral("Name:"), m_name);
    m_adapter = new QComboBox(general);
    m_adapter->addItem(QStringLiteral("Any adapter"), QString());
    const QString bound = settings.value(QStringLiteral("connection.interface-name"));
    QStringList choices = adapters;
    if (!bound.isEmpty() && !choices.contains(bound))
        choices << bound;
    for (const QString &a : std::as_const(choices))
        m_adapter->addItem(a, a);
    m_adapter->setCurrentIndex(qMax(0, m_adapter->findData(bound)));
    gForm->addRow(QStringLiteral("Connect using:"), m_adapter);
    m_autoconnect = new QCheckBox(QStringLiteral("Connect automatically when the adapter is available"), general);
    m_autoconnect->setChecked(settings.value(QStringLiteral("connection.autoconnect")) != QLatin1String("no"));
    gForm->addRow(QString(), m_autoconnect);
    m_priority = new QSpinBox(general);
    m_priority->setRange(-999, 999);
    m_priority->setValue(settings.value(QStringLiteral("connection.autoconnect-priority")).toInt());
    m_priority->setToolTip(QStringLiteral("Of several profiles for one adapter, the highest connects"));
    gForm->addRow(QStringLiteral("Priority:"), m_priority);
    auto *uuid = new QLabel(settings.value(QStringLiteral("connection.uuid")), general);
    uuid->setTextInteractionFlags(Qt::TextSelectableByMouse);
    uuid->setStyleSheet(QStringLiteral("color: gray"));
    gForm->addRow(QStringLiteral("UUID:"), uuid);

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(general, QStringLiteral("General"));
    if (settings.contains(QStringLiteral("ipv4.method"))) {
        m_tabs->addTab(buildIpPage(m_ip4, false), QStringLiteral("IPv4"));
        loadIp(m_ip4, QStringLiteral("ipv4."));
    }
    if (settings.contains(QStringLiteral("ipv6.method"))) {
        m_tabs->addTab(buildIpPage(m_ip6, true), QStringLiteral("IPv6"));
        loadIp(m_ip6, QStringLiteral("ipv6."));
    }

    if (m_ethernet) {
        auto *eth = new QWidget(this);
        auto *eForm = new QFormLayout(eth);
        m_mtu = new QSpinBox(eth);
        m_mtu->setRange(0, 65535);
        m_mtu->setSpecialValueText(QStringLiteral("Automatic"));
        const QString mtu = settings.value(QStringLiteral("802-3-ethernet.mtu"));
        m_mtu->setValue(mtu == QLatin1String("auto") ? 0 : mtu.toInt());
        m_mtu->setToolTip(QStringLiteral("1500 is standard; 9000 (jumbo frames) only when every device on the link supports it"));
        eForm->addRow(QStringLiteral("MTU:"), m_mtu);
        m_mac = new QComboBox(eth);
        m_mac->setEditable(true);
        m_mac->addItem(QStringLiteral("The adapter's own (default)"), QString());
        m_mac->addItem(QStringLiteral("Permanent (burnt-in)"), QStringLiteral("permanent"));
        m_mac->addItem(QStringLiteral("Keep the current one"), QStringLiteral("preserve"));
        m_mac->addItem(QStringLiteral("Random on every connect"), QStringLiteral("random"));
        m_mac->addItem(QStringLiteral("Stable per network"), QStringLiteral("stable"));
        const QString mac = settings.value(QStringLiteral("802-3-ethernet.cloned-mac-address"));
        const int idx = m_mac->findData(mac);
        if (idx >= 0)
            m_mac->setCurrentIndex(idx);
        else
            m_mac->setEditText(mac);
        m_mac->setToolTip(QStringLiteral("Or type a MAC address such as 02:00:00:12:34:56"));
        eForm->addRow(QStringLiteral("MAC address:"), m_mac);
        const QString hw = settings.value(QStringLiteral("802-3-ethernet.mac-address"));
        if (!hw.isEmpty())
            eForm->addRow(QStringLiteral("Only on adapter:"), new QLabel(hw, eth));
        m_tabs->addTab(eth, QStringLiteral("Ethernet"));
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_tabs);
    layout->addWidget(buttons);
    resize(540, 560);
}

QWidget *ConnectionDialog::buildIpPage(IpPage &page, bool ipv6)
{
    auto *w = new QWidget(this);
    auto *layout = new QVBoxLayout(w);

    auto *addrBox = new QGroupBox(QStringLiteral("IP address"), w);
    auto *aForm = new QFormLayout(addrBox);
    page.method = new QComboBox(addrBox);
    if (ipv6) {
        page.method->addItem(QStringLiteral("Obtain automatically (SLAAC and DHCPv6)"), QStringLiteral("auto"));
        page.method->addItem(QStringLiteral("Obtain automatically, DHCPv6 only"), QStringLiteral("dhcp"));
        page.method->addItem(QStringLiteral("Use the following addresses"), QStringLiteral("manual"));
        page.method->addItem(QStringLiteral("Link-local only"), QStringLiteral("link-local"));
        page.method->addItem(QStringLiteral("Ignore (leave as the system set it)"), QStringLiteral("ignore"));
        page.method->addItem(QStringLiteral("Disabled"), QStringLiteral("disabled"));
    } else {
        page.method->addItem(QStringLiteral("Obtain an IP address automatically (DHCP)"), QStringLiteral("auto"));
        page.method->addItem(QStringLiteral("Use the following IP addresses"), QStringLiteral("manual"));
        page.method->addItem(QStringLiteral("Link-local only (169.254.x.x)"), QStringLiteral("link-local"));
        page.method->addItem(QStringLiteral("Share this computer's connection"), QStringLiteral("shared"));
        page.method->addItem(QStringLiteral("Disabled"), QStringLiteral("disabled"));
    }
    aForm->addRow(QStringLiteral("Method:"), page.method);
    page.addresses = new QPlainTextEdit(addrBox);
    page.addresses->setPlaceholderText(ipv6 ? QStringLiteral("2001:db8::10/64\none per line")
                                            : QStringLiteral("192.168.1.20/24  or  192.168.1.20 255.255.255.0\none per line"));
    page.addresses->setMaximumHeight(page.addresses->fontMetrics().height() * 4 + 12);
    page.addresses->setTabChangesFocus(true);
    aForm->addRow(QStringLiteral("Addresses:"), page.addresses);
    page.gateway = new QLineEdit(addrBox);
    page.gateway->setPlaceholderText(ipv6 ? QStringLiteral("e.g. fe80::1") : QStringLiteral("e.g. 192.168.1.1"));
    aForm->addRow(QStringLiteral("Default gateway:"), page.gateway);
    layout->addWidget(addrBox);

    auto *dnsBox = new QGroupBox(QStringLiteral("DNS"), w);
    auto *dForm = new QFormLayout(dnsBox);
    page.autoDns = new QCheckBox(QStringLiteral("Use the DNS servers the network provides"), dnsBox);
    dForm->addRow(QString(), page.autoDns);
    page.dns = new QLineEdit(dnsBox);
    page.dns->setPlaceholderText(ipv6 ? QStringLiteral("e.g. 2606:4700:4700::1111") : QStringLiteral("e.g. 192.168.1.1, 1.1.1.1"));
    dForm->addRow(QStringLiteral("DNS servers:"), page.dns);
    page.search = new QLineEdit(dnsBox);
    page.search->setPlaceholderText(QStringLiteral("e.g. example.local"));
    dForm->addRow(QStringLiteral("Search domains:"), page.search);
    layout->addWidget(dnsBox);

    auto *advBox = new QGroupBox(QStringLiteral("Routing"), w);
    auto *rForm = new QFormLayout(advBox);
    page.metric = new QSpinBox(advBox);
    page.metric->setRange(-1, 999999);
    page.metric->setSpecialValueText(QStringLiteral("Automatic"));
    page.metric->setToolTip(QStringLiteral("Lower wins: with two connected adapters, the one with the lower metric carries the traffic"));
    rForm->addRow(QStringLiteral("Metric:"), page.metric);
    page.neverDefault = new QCheckBox(QStringLiteral("Use only for its own network, never as the default route"), advBox);
    rForm->addRow(QString(), page.neverDefault);
    layout->addWidget(advBox);
    layout->addStretch(1);

    connect(page.method, &QComboBox::currentIndexChanged, this, [this, &page] { updateIpPage(page); });
    connect(page.autoDns, &QCheckBox::toggled, this, [this, &page] { updateIpPage(page); });
    return w;
}

void ConnectionDialog::loadIp(IpPage &page, const QString &prefix)
{
    const auto v = [&](const char *key) { return m_settings.value(prefix + QLatin1String(key)); };
    const int idx = page.method->findData(v("method"));
    if (idx >= 0) {
        page.method->setCurrentIndex(idx);
    } else {
        page.method->addItem(v("method"), v("method")); // a method this dialog has no words for
        page.method->setCurrentIndex(page.method->count() - 1);
    }
    page.addresses->setPlainText(splitList(v("addresses")).join(u'\n'));
    page.gateway->setText(v("gateway"));
    page.autoDns->setChecked(v("ignore-auto-dns") != QLatin1String("yes"));
    page.dns->setText(splitList(v("dns")).join(QStringLiteral(", ")));
    page.search->setText(splitList(v("dns-search")).join(QStringLiteral(", ")));
    page.metric->setValue(v("route-metric").isEmpty() ? -1 : v("route-metric").toInt());
    page.neverDefault->setChecked(v("never-default") == QLatin1String("yes"));
    updateIpPage(page);
}

void ConnectionDialog::updateIpPage(IpPage &page)
{
    const QString m = page.method->currentData().toString();
    const bool manual = m == QLatin1String("manual");
    const bool off = m == QLatin1String("disabled") || m == QLatin1String("ignore");
    const bool automatic = m == QLatin1String("auto") || m == QLatin1String("dhcp");
    page.addresses->setEnabled(manual || automatic); // extra static addresses are allowed with DHCP
    page.gateway->setEnabled(manual);
    page.autoDns->setEnabled(automatic);
    page.dns->setEnabled(!off);
    page.search->setEnabled(!off);
    page.metric->setEnabled(!off);
    page.neverDefault->setEnabled(!off);
}

void ConnectionDialog::desiredIp(const IpPage &page, const QString &prefix, bool ipv6, QMap<QString, QString> &out) const
{
    const QString m = page.method->currentData().toString();
    out.insert(prefix + QStringLiteral("method"), m);
    QStringList addrs;
    for (const QString &line : page.addresses->toPlainText().split(u'\n', Qt::SkipEmptyParts)) {
        for (const QString &part : line.split(u',', Qt::SkipEmptyParts)) {
            QString err;
            const QString a = normalizeAddress(part, ipv6, &err);
            if (!a.isEmpty())
                addrs << a;
        }
    }
    const bool manual = m == QLatin1String("manual");
    const bool automatic = m == QLatin1String("auto") || m == QLatin1String("dhcp");
    out.insert(prefix + QStringLiteral("addresses"), manual || automatic ? addrs.join(u',') : QString());
    out.insert(prefix + QStringLiteral("gateway"), manual ? page.gateway->text().trimmed() : QString());
    out.insert(prefix + QStringLiteral("ignore-auto-dns"), yesNo(automatic && !page.autoDns->isChecked()));
    out.insert(prefix + QStringLiteral("dns"), splitList(page.dns->text()).join(u','));
    out.insert(prefix + QStringLiteral("dns-search"), splitList(page.search->text()).join(u','));
    out.insert(prefix + QStringLiteral("route-metric"), QString::number(page.metric->value()));
    out.insert(prefix + QStringLiteral("never-default"), yesNo(page.neverDefault->isChecked()));
}

QMap<QString, QString> ConnectionDialog::desired() const
{
    QMap<QString, QString> out;
    out.insert(QStringLiteral("connection.id"), m_name->text().trimmed());
    out.insert(QStringLiteral("connection.interface-name"), m_adapter->currentData().toString());
    out.insert(QStringLiteral("connection.autoconnect"), yesNo(m_autoconnect->isChecked()));
    out.insert(QStringLiteral("connection.autoconnect-priority"), QString::number(m_priority->value()));
    if (m_ip4.method)
        desiredIp(m_ip4, QStringLiteral("ipv4."), false, out);
    if (m_ip6.method)
        desiredIp(m_ip6, QStringLiteral("ipv6."), true, out);
    if (m_ethernet) {
        out.insert(QStringLiteral("802-3-ethernet.mtu"), m_mtu->value() == 0 ? QStringLiteral("auto") : QString::number(m_mtu->value()));
        const int idx = m_mac->findText(m_mac->currentText());
        out.insert(QStringLiteral("802-3-ethernet.cloned-mac-address"),
                   idx >= 0 ? m_mac->itemData(idx).toString() : m_mac->currentText().trimmed());
    }
    return out;
}

QList<QPair<QString, QString>> ConnectionDialog::changes() const
{
    static const QStringList lists{QStringLiteral("ipv4.addresses"), QStringLiteral("ipv4.dns"), QStringLiteral("ipv4.dns-search"),
                                   QStringLiteral("ipv6.addresses"), QStringLiteral("ipv6.dns"), QStringLiteral("ipv6.dns-search")};
    QList<QPair<QString, QString>> out;
    const QMap<QString, QString> want = desired();
    for (auto it = want.cbegin(); it != want.cend(); ++it) {
        QString have = m_settings.value(it.key());
        // nmcli's spellings of "nothing set".
        if (it.key().endsWith(QLatin1String("route-metric")) && have.isEmpty())
            have = QStringLiteral("-1");
        if (it.key() == QLatin1String("802-3-ethernet.mtu") && (have.isEmpty() || have == QLatin1String("0")))
            have = QStringLiteral("auto");
        if (it.key().endsWith(QLatin1String("autoconnect-priority")) && have.isEmpty())
            have = QStringLiteral("0");
        if (lists.contains(it.key()))
            have = normalizedList(have);
        if (have != it.value())
            out << qMakePair(it.key(), it.value());
    }
    // The method last but in the same call: nmcli checks the result as a
    // whole, so "manual" and its addresses arrive together.
    return out;
}

bool ConnectionDialog::addressingChanged() const
{
    for (const auto &kv : changes()) {
        if (kv.first.startsWith(QLatin1String("ipv")) || kv.first.startsWith(QLatin1String("802-3-ethernet.")))
            return true;
    }
    return false;
}

bool ConnectionDialog::validateIp(const IpPage &page, bool ipv6, QString *error) const
{
    const QString fam = ipv6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4");
    const QString m = page.method->currentData().toString();
    int count = 0;
    if (page.addresses->isEnabled()) {
        for (const QString &line : page.addresses->toPlainText().split(u'\n', Qt::SkipEmptyParts)) {
            for (const QString &part : line.split(u',', Qt::SkipEmptyParts)) {
                if (part.trimmed().isEmpty())
                    continue;
                QString err;
                if (normalizeAddress(part, ipv6, &err).isEmpty()) {
                    *error = fam + QStringLiteral(": ") + err;
                    return false;
                }
                ++count;
            }
        }
    }
    if (m == QLatin1String("manual") && count == 0) {
        *error = QStringLiteral("%1: \"Use the following addresses\" needs at least one address.").arg(fam);
        return false;
    }
    const auto family = ipv6 ? QAbstractSocket::IPv6Protocol : QAbstractSocket::IPv4Protocol;
    const QString gw = page.gateway->text().trimmed();
    if (page.gateway->isEnabled() && !gw.isEmpty() && QHostAddress(gw).protocol() != family) {
        *error = QStringLiteral("%1: the gateway \"%2\" is not an %1 address.").arg(fam, gw);
        return false;
    }
    if (page.dns->isEnabled()) {
        for (const QString &d : splitList(page.dns->text())) {
            if (QHostAddress(d).protocol() != family) {
                *error = QStringLiteral("%1: the DNS server \"%2\" is not an %1 address.").arg(fam, d);
                return false;
            }
        }
    }
    return true;
}

void ConnectionDialog::accept()
{
    if (m_name->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("The connection needs a name."));
        m_tabs->setCurrentIndex(0);
        return;
    }
    QString error;
    if ((m_ip4.method && !validateIp(m_ip4, false, &error)) || (m_ip6.method && !validateIp(m_ip6, true, &error))) {
        QMessageBox::warning(this, windowTitle(), error);
        m_tabs->setCurrentIndex(error.startsWith(QLatin1String("IPv6")) ? m_tabs->count() - (m_ethernet ? 2 : 1) : 1);
        return;
    }
    if (m_ethernet) {
        const QString mac = desired().value(QStringLiteral("802-3-ethernet.cloned-mac-address"));
        static const QRegularExpression macRe(QStringLiteral("^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$"));
        static const QStringList words{QString(), QStringLiteral("permanent"), QStringLiteral("preserve"),
                                       QStringLiteral("random"), QStringLiteral("stable")};
        if (!words.contains(mac) && !macRe.match(mac).hasMatch()) {
            QMessageBox::warning(this, windowTitle(), QStringLiteral("\"%1\" is not a MAC address (like 02:00:00:12:34:56).").arg(mac));
            m_tabs->setCurrentIndex(m_tabs->count() - 1);
            return;
        }
    }
    QDialog::accept();
}
