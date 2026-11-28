#include "core/Nm.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <algorithm>

namespace {

QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QLatin1String(name), {QStringLiteral("/usr/bin"), QStringLiteral("/bin"),
                                                                QStringLiteral("/usr/sbin"), QStringLiteral("/sbin")});
}

QString nmcli()
{
    static const QString path = tool("nmcli");
    return path;
}

struct Run
{
    QByteArray out;
    QString err;
    int code = -1;
};

Run run(const QString &exe, const QStringList &args, int timeoutMs = 90000)
{
    Run r;
    if (exe.isEmpty()) {
        r.err = QStringLiteral("not installed");
        return r;
    }
    QProcess p;
    // Untranslated: the values parsed here ("connected", "yes") are nmcli's
    // English words, whatever the desktop's language.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p.setProcessEnvironment(env);
    p.start(exe, args);
    if (!p.waitForStarted(5000)) {
        r.err = p.errorString();
        return r;
    }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        r.err = QStringLiteral("no answer in time");
        return r;
    }
    r.out = p.readAllStandardOutput();
    r.err = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
    r.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    return r;
}

Nm::Result result(const Run &r)
{
    Nm::Result res;
    res.ok = r.code == 0;
    if (!res.ok) {
        res.message = r.err.isEmpty() ? QString::fromUtf8(r.out).trimmed() : r.err;
        res.message.remove(QStringLiteral("Error: "));
        if (res.message.isEmpty())
            res.message = QStringLiteral("nmcli failed");
    }
    return res;
}

QString readSys(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}

} // namespace

QStringList Nm::splitTerse(const QString &line)
{
    QStringList out;
    QString cur;
    for (qsizetype i = 0; i < line.size(); ++i) {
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

QString Nm::Device::statusText() const
{
    if (state == QLatin1String("unmanaged"))
        return QStringLiteral("Not managed by NetworkManager");
    if (state.startsWith(QLatin1String("connected")))
        return QStringLiteral("Connected");
    if (state == QLatin1String("unavailable"))
        return carrier ? QStringLiteral("Unavailable") : QStringLiteral("Network cable unplugged");
    if (state == QLatin1String("disconnected"))
        return QStringLiteral("Disconnected");
    if (state.startsWith(QLatin1String("connecting")))
        return QStringLiteral("Connecting…");
    if (state == QLatin1String("deactivating"))
        return QStringLiteral("Disconnecting…");
    return state;
}

bool Nm::available()
{
    return !nmcli().isEmpty();
}

Nm::Snapshot Nm::read()
{
    Snapshot s;
    if (!available()) {
        s.error = QStringLiteral("nmcli was not found: is NetworkManager installed?");
        return s;
    }

    // Every device's details in one call: "FIELD:value" lines, devices
    // separated by an empty line.
    const Run shown = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("device"), QStringLiteral("show")});
    if (shown.code != 0) {
        s.error = shown.err;
        return s;
    }
    Device cur;
    const auto flush = [&] {
        if (!cur.name.isEmpty())
            s.devices << cur;
        cur = Device();
    };
    for (const QByteArray &raw : shown.out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.isEmpty()) {
            flush();
            continue;
        }
        const qsizetype colon = line.indexOf(u':');
        if (colon < 0)
            continue;
        const QString key = line.left(colon);
        const QString value = splitTerse(line.mid(colon + 1)).join(u':');
        const QString base = key.section(u'[', 0, 0);
        if (key == QLatin1String("GENERAL.DEVICE")) {
            flush();
            cur.name = value;
        } else if (key == QLatin1String("GENERAL.TYPE")) cur.type = value;
        else if (key == QLatin1String("GENERAL.HWADDR")) cur.mac = value;
        else if (key == QLatin1String("GENERAL.MTU")) cur.mtu = value.toInt();
        else if (key == QLatin1String("GENERAL.STATE")) {
            // "100 (connected)", "100 (connected (externally))"
            const qsizetype open = value.indexOf(u'(');
            cur.state = open >= 0 && value.endsWith(u')') ? value.mid(open + 1).chopped(1) : value;
        }
        else if (key == QLatin1String("GENERAL.CONNECTION")) cur.connection = value == QLatin1String("--") ? QString() : value;
        else if (key == QLatin1String("GENERAL.CON-UUID")) cur.connectionUuid = value == QLatin1String("--") ? QString() : value;
        else if (key == QLatin1String("GENERAL.VENDOR")) cur.vendor = value;
        else if (key == QLatin1String("GENERAL.PRODUCT")) cur.product = value;
        else if (key == QLatin1String("GENERAL.DRIVER")) cur.driver = value;
        else if (key == QLatin1String("GENERAL.DRIVER-VERSION")) cur.driverVersion = value;
        else if (key == QLatin1String("GENERAL.FIRMWARE-VERSION")) cur.firmware = value;
        else if (key == QLatin1String("WIRED-PROPERTIES.CARRIER")) cur.carrier = value == QLatin1String("on");
        else if (base == QLatin1String("IP4.ADDRESS")) cur.ip4 << value;
        else if (base == QLatin1String("IP6.ADDRESS")) cur.ip6 << value;
        else if (key == QLatin1String("IP4.GATEWAY")) cur.gateway4 = value == QLatin1String("--") ? QString() : value;
        else if (key == QLatin1String("IP6.GATEWAY")) cur.gateway6 = value == QLatin1String("--") ? QString() : value;
        else if (base == QLatin1String("IP4.DNS")) cur.dns4 << value;
        else if (base == QLatin1String("IP6.DNS")) cur.dns6 << value;
        else if (base == QLatin1String("IP4.DOMAIN")) cur.domains << value;
        else if (base == QLatin1String("IP4.ROUTE") && value.contains(QLatin1String("dst = 0.0.0.0/0"))) cur.defaultRoute = true;
        else if (base == QLatin1String("DHCP4.OPTION")) {
            const qsizetype eq = value.indexOf(QLatin1String(" = "));
            if (eq > 0)
                cur.dhcp4.insert(value.left(eq), value.mid(eq + 3));
        }
    }
    flush();
    // The hardware fields are not in the default output: one more call for all.
    const Run general = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("GENERAL"),
                                      QStringLiteral("device"), QStringLiteral("show")});
    Device *hw = nullptr;
    for (const QByteArray &raw : general.out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        const qsizetype colon = line.indexOf(u':');
        if (colon < 0)
            continue;
        const QString key = line.left(colon);
        const QString value = splitTerse(line.mid(colon + 1)).join(u':');
        if (key == QLatin1String("GENERAL.DEVICE")) {
            hw = nullptr;
            for (Device &d : s.devices)
                if (d.name == value)
                    hw = &d;
        } else if (!hw) {
            continue;
        } else if (key == QLatin1String("GENERAL.VENDOR")) hw->vendor = value;
        else if (key == QLatin1String("GENERAL.PRODUCT")) hw->product = value;
        else if (key == QLatin1String("GENERAL.DRIVER")) hw->driver = value == QLatin1String("unknown") ? QString() : value;
        else if (key == QLatin1String("GENERAL.DRIVER-VERSION")) hw->driverVersion = value;
        else if (key == QLatin1String("GENERAL.FIRMWARE-VERSION")) hw->firmware = value;
    }
    for (Device &d : s.devices) {
        // The link speed, when there is a link (else the kernel says -1 or nothing).
        bool ok = false;
        const int speed = readSys(QStringLiteral("/sys/class/net/%1/speed").arg(d.name)).toInt(&ok);
        if (d.type != QLatin1String("ethernet"))
            d.carrier = readSys(QStringLiteral("/sys/class/net/%1/carrier").arg(d.name)) == QLatin1String("1");
        // Some adapters report a speed without a link (a USB one says 10).
        d.speedMbps = ok && speed > 0 && (d.carrier || d.isConnected()) ? speed : -1;
    }
    s.devices.erase(std::remove_if(s.devices.begin(), s.devices.end(),
                                   [](const Device &d) { return d.type == QLatin1String("loopback"); }),
                    s.devices.end());

    const Run cons = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("-f"),
                                   QStringLiteral("NAME,UUID,TYPE,DEVICE,AUTOCONNECT,ACTIVE,TIMESTAMP"),
                                   QStringLiteral("connection"), QStringLiteral("show")});
    for (const QByteArray &raw : cons.out.split('\n')) {
        const QStringList f = splitTerse(QString::fromUtf8(raw));
        if (f.size() < 7 || f.at(2) == QLatin1String("loopback"))
            continue;
        Connection c;
        c.name = f.at(0);
        c.uuid = f.at(1);
        c.type = f.at(2);
        c.device = f.at(3);
        c.autoconnect = f.at(4) == QLatin1String("yes");
        c.active = f.at(5) == QLatin1String("yes");
        const qint64 ts = f.at(6).toLongLong();
        if (ts > 0)
            c.lastUsed = QDateTime::fromSecsSinceEpoch(ts);
        s.connections << c;
    }
    // Which adapter each profile is tied to: one more field, for all at once.
    QStringList boundArgs{QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("connection.uuid,connection.interface-name"),
                          QStringLiteral("connection"), QStringLiteral("show")};
    for (const Connection &c : std::as_const(s.connections))
        boundArgs << QStringLiteral("uuid") << c.uuid;
    QHash<QString, QString> ifaceByUuid;
    if (!s.connections.isEmpty()) {
        const Run bound = run(nmcli(), boundArgs);
        QString uuid;
        for (const QByteArray &raw : bound.out.split('\n')) {
            const QString line = QString::fromUtf8(raw);
            if (line.startsWith(QLatin1String("connection.uuid:")))
                uuid = line.mid(16);
            else if (line.startsWith(QLatin1String("connection.interface-name:")))
                ifaceByUuid.insert(uuid, splitTerse(line.mid(26)).join(u':'));
        }
    }
    for (Connection &c : s.connections)
        c.boundTo = ifaceByUuid.value(c.uuid);
    std::sort(s.connections.begin(), s.connections.end(),
              [](const Connection &a, const Connection &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });

    s.hostname = QString::fromUtf8(run(tool("hostname"), {}).out).trimmed();
    s.networkingEnabled = QString::fromUtf8(run(nmcli(), {QStringLiteral("networking")}).out).trimmed() == QLatin1String("enabled");
    QFile resolv(QStringLiteral("/etc/resolv.conf"));
    if (resolv.open(QIODevice::ReadOnly)) {
        for (const QByteArray &raw : resolv.readAll().split('\n')) {
            const QList<QByteArray> f = raw.simplified().split(' ');
            if (f.size() >= 2 && f.at(0) == "nameserver")
                s.dnsInUse << QString::fromLatin1(f.at(1));
        }
    }
    return s;
}

QMap<QString, QString> Nm::settings(const QString &uuid, QString *error)
{
    QMap<QString, QString> out;
    const Run r = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("connection"), QStringLiteral("show"), QStringLiteral("uuid"), uuid});
    if (r.code != 0) {
        *error = r.err;
        return out;
    }
    for (const QByteArray &raw : r.out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        const qsizetype colon = line.indexOf(u':');
        if (colon <= 0)
            continue;
        const QString key = line.left(colon);
        // Only the profile's settings (lower case); the upper-case lines are
        // the live state of an active profile.
        if (!key.at(0).isLower())
            continue;
        QString value = splitTerse(line.mid(colon + 1)).join(u':');
        if (value == QLatin1String("--"))
            value.clear();
        out.insert(key, value);
    }
    return out;
}

Nm::Result Nm::modify(const QString &uuid, const QList<QPair<QString, QString>> &changes)
{
    if (changes.isEmpty())
        return Result{true, QString()};
    QStringList args{QStringLiteral("connection"), QStringLiteral("modify"), QStringLiteral("uuid"), uuid};
    for (const auto &kv : changes)
        args << kv.first << kv.second;
    return result(run(nmcli(), args));
}

Nm::Result Nm::reapply(const QString &device)
{
    return result(run(nmcli(), {QStringLiteral("device"), QStringLiteral("reapply"), device}));
}

Nm::Result Nm::up(const QString &uuid)
{
    return result(run(nmcli(), {QStringLiteral("connection"), QStringLiteral("up"), QStringLiteral("uuid"), uuid}));
}

Nm::Result Nm::down(const QString &uuid)
{
    return result(run(nmcli(), {QStringLiteral("connection"), QStringLiteral("down"), QStringLiteral("uuid"), uuid}));
}

Nm::Result Nm::connectDevice(const QString &device)
{
    return result(run(nmcli(), {QStringLiteral("device"), QStringLiteral("connect"), device}));
}

Nm::Result Nm::disconnectDevice(const QString &device)
{
    return result(run(nmcli(), {QStringLiteral("device"), QStringLiteral("disconnect"), device}));
}

Nm::Result Nm::addEthernet(const QString &name, const QString &device, QString *uuid)
{
    QStringList args{QStringLiteral("connection"), QStringLiteral("add"), QStringLiteral("type"), QStringLiteral("ethernet"),
                     QStringLiteral("con-name"), name};
    args << QStringLiteral("ifname") << (device.isEmpty() ? QStringLiteral("*") : device);
    const Run r = run(nmcli(), args);
    // "Connection 'x' (uuid) successfully added."
    const QString out = QString::fromUtf8(r.out);
    const qsizetype open = out.indexOf(u'('), close = out.indexOf(u')', open);
    if (uuid && open >= 0 && close > open)
        *uuid = out.mid(open + 1, close - open - 1);
    return result(r);
}

Nm::Result Nm::remove(const QString &uuid)
{
    return result(run(nmcli(), {QStringLiteral("connection"), QStringLiteral("delete"), QStringLiteral("uuid"), uuid}));
}

Nm::Result Nm::setHostname(const QString &name)
{
    return result(run(tool("hostnamectl"), {QStringLiteral("set-hostname"), QStringLiteral("--"), name}, 180000));
}

QList<Nm::AccessPoint> Nm::scan(const QString &device, bool rescan)
{
    QList<AccessPoint> out;
    const Run r = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,BSSID,SIGNAL,SECURITY,CHAN"),
                                QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("list"), QStringLiteral("ifname"),
                                device, QStringLiteral("--rescan"), rescan ? QStringLiteral("yes") : QStringLiteral("no")});
    for (const QByteArray &raw : r.out.split('\n')) {
        const QStringList f = splitTerse(QString::fromUtf8(raw));
        if (f.size() < 6 || f.at(1).isEmpty())
            continue; // hidden networks have no name to show
        AccessPoint ap;
        ap.inUse = f.at(0) == QLatin1String("*");
        ap.ssid = f.at(1);
        ap.bssid = f.at(2);
        ap.signal = f.at(3).toInt();
        ap.security = f.at(4);
        ap.channel = f.at(5).toInt();
        out << ap;
    }
    std::sort(out.begin(), out.end(), [](const AccessPoint &a, const AccessPoint &b) { return a.signal > b.signal; });
    return out;
}

Nm::Result Nm::connectWifi(const QString &device, const QString &ssid, const QString &password)
{
    QStringList args{QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("connect"), ssid,
                     QStringLiteral("ifname"), device};
    QTemporaryFile secrets(QDir::tempPath() + QStringLiteral("/lcp-wifi-XXXXXX"));
    if (!password.isEmpty()) {
        // passwd-file: "802-11-wireless-security.psk:<password>"; readable by
        // this user only (QTemporaryFile creates it 0600) and gone afterwards.
        if (!secrets.open())
            return Result{false, QStringLiteral("no private temporary file for the password")};
        QByteArray pw = password.toUtf8();
        pw.replace('\n', "");
        secrets.write("802-11-wireless-security.psk:" + pw + '\n');
        secrets.flush();
        args << QStringLiteral("passwd-file") << secrets.fileName();
    }
    return result(run(nmcli(), args));
}

Nm::Counters Nm::counters(const QString &device)
{
    Counters c;
    const QString base = QStringLiteral("/sys/class/net/%1/statistics/").arg(device);
    c.rxBytes = readSys(base + QStringLiteral("rx_bytes")).toULongLong();
    c.txBytes = readSys(base + QStringLiteral("tx_bytes")).toULongLong();
    c.rxPackets = readSys(base + QStringLiteral("rx_packets")).toULongLong();
    c.txPackets = readSys(base + QStringLiteral("tx_packets")).toULongLong();
    return c;
}

QMap<QString, QString> Nm::permissions()
{
    QMap<QString, QString> out;
    const Run r = run(nmcli(), {QStringLiteral("-t"), QStringLiteral("general"), QStringLiteral("permissions")});
    for (const QByteArray &raw : r.out.split('\n')) {
        const QStringList f = splitTerse(QString::fromUtf8(raw));
        if (f.size() >= 2)
            out.insert(f.at(0).section(u'.', 3), f.at(1)); // "settings.modify.system" -> yes/no/auth
    }
    return out;
}

Nm::Result Nm::setNetworking(bool on)
{
    return result(run(nmcli(), {QStringLiteral("networking"), on ? QStringLiteral("on") : QStringLiteral("off")}));
}

QList<Nm::Check> Nm::diagnose(const Device &d)
{
    QList<Check> out;
    const auto add = [&](const QString &what, bool ok, const QString &detail) {
        out << Check{what, ok, detail};
        return ok;
    };
    if (!add(QStringLiteral("Adapter managed"), d.isManaged(),
             d.isManaged() ? QStringLiteral("NetworkManager manages %1").arg(d.name)
                           : QStringLiteral("%1 is not managed by NetworkManager (set up elsewhere)").arg(d.name)))
        return out;
    const bool link = d.carrier || d.isConnected();
    if (!add(QStringLiteral("Link"), link,
             link ? (d.speedMbps > 0 ? QStringLiteral("Link up at %1 Mbps").arg(d.speedMbps) : QStringLiteral("Link up"))
                  : QStringLiteral("No link: check the cable, the port on the other end, or that the switch is on")))
        return out;
    if (!add(QStringLiteral("Connection"), d.isConnected(),
             d.isConnected() ? QStringLiteral("Connected with \"%1\"").arg(d.connection)
                             : QStringLiteral("Not connected (%1): connect it, or check its connection's settings").arg(d.state)))
        return out;
    const bool hasIp = !d.ip4.isEmpty() || !d.ip6.isEmpty();
    if (!add(QStringLiteral("IP address"), hasIp,
             hasIp ? (d.ip4 + d.ip6).join(QStringLiteral(", "))
                   : QStringLiteral("No address: no DHCP answer, or IPv4 and IPv6 are both off")))
        return out;
    if (d.gateway4.isEmpty()) {
        add(QStringLiteral("Default gateway"), true, QStringLiteral("None on this adapter (only its own network is reached through it)"));
    } else {
        const Run ping = run(tool("ping"), {QStringLiteral("-c"), QStringLiteral("2"), QStringLiteral("-W"), QStringLiteral("1"),
                                            QStringLiteral("-I"), d.name, d.gateway4}, 10000);
        add(QStringLiteral("Default gateway"), ping.code == 0,
            ping.code == 0 ? QStringLiteral("%1 answers").arg(d.gateway4)
                           : QStringLiteral("%1 does not answer ping (some routers do not; if the rest fails too, the router is the problem)").arg(d.gateway4));
    }
    // Name resolution through the system's resolver, as every program does.
    const Run dns = run(tool("getent"), {QStringLiteral("ahosts"), QStringLiteral("deb.debian.org")}, 15000);
    const QString addr = QString::fromUtf8(dns.out).section(u' ', 0, 0).trimmed();
    add(QStringLiteral("Name resolution (DNS)"), dns.code == 0,
        dns.code == 0 ? QStringLiteral("deb.debian.org resolves to %1").arg(addr)
                      : QStringLiteral("deb.debian.org does not resolve: the DNS servers do not answer"));
    // NetworkManager's own connectivity check (its configured URL).
    const Run conn = run(nmcli(), {QStringLiteral("networking"), QStringLiteral("connectivity"), QStringLiteral("check")}, 30000);
    const QString state = QString::fromUtf8(conn.out).trimmed();
    QString detail;
    if (state == QLatin1String("full"))
        detail = QStringLiteral("Full internet access");
    else if (state == QLatin1String("portal"))
        detail = QStringLiteral("Behind a captive portal: sign in through a web browser");
    else if (state == QLatin1String("limited"))
        detail = QStringLiteral("Limited: the local network works, the internet does not");
    else if (state == QLatin1String("none"))
        detail = QStringLiteral("No network");
    else
        detail = QStringLiteral("Not checked (NetworkManager's connectivity check is off: %1)").arg(state.isEmpty() ? conn.err : state);
    add(QStringLiteral("Internet"), state == QLatin1String("full") || state == QLatin1String("unknown") || state.isEmpty(), detail);
    return out;
}
