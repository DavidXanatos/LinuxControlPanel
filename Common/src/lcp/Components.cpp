#include "lcp/Components.h"

const QList<Lcp::Component> &Lcp::components()
{
    static const QList<Component> list{
        {QStringLiteral("devicemanager"), QStringLiteral("Device Manager"), QStringLiteral("devmgmt.msc"),
         QStringLiteral("Every device in the machine, its driver, resources and problems"), QStringLiteral("computer"),
         QStringLiteral("Hardware and Sound"), true,
         {QStringLiteral("hardware"), QStringLiteral("devices"), QStringLiteral("drivers"), QStringLiteral("pci"),
          QStringLiteral("usb"), QStringLiteral("hdwwiz")},
         QString(), QString()},
        {QStringLiteral("networksettings"), QStringLiteral("Network Settings"), QStringLiteral("ncpa.cpl"),
         QStringLiteral("Network adapters, connections, IP addresses, DNS and Wi-Fi"), QStringLiteral("preferences-system-network"),
         QStringLiteral("Network and Internet"), false,
         {QStringLiteral("network"), QStringLiteral("connections"), QStringLiteral("adapter"), QStringLiteral("ethernet"),
          QStringLiteral("wifi"), QStringLiteral("wlan"), QStringLiteral("ip"), QStringLiteral("dns"), QStringLiteral("dhcp"),
          QStringLiteral("hostname"), QStringLiteral("computer name")},
         QString(), QString()},
        {QStringLiteral("router"), QStringLiteral("Router and Firewall"), QStringLiteral("wf.msc"),
         QStringLiteral("Firewall rules, NAT and port forwarding, interfaces, routes, DHCP and DNS servers: WinBox for Linux"),
         QStringLiteral("security-high"), QStringLiteral("Network and Internet"), true,
         {QStringLiteral("firewall"), QStringLiteral("firewall.cpl"), QStringLiteral("winbox"), QStringLiteral("nftables"),
          QStringLiteral("iptables"), QStringLiteral("nat"), QStringLiteral("port forwarding"), QStringLiteral("masquerade"),
          QStringLiteral("routing"), QStringLiteral("routes"), QStringLiteral("vlan"), QStringLiteral("bridge"), QStringLiteral("dhcp server"),
          QStringLiteral("dns server"), QStringLiteral("dnsmasq"), QStringLiteral("wireguard"), QStringLiteral("qos")},
         QString(), QString()},
        {QStringLiteral("usermanager"), QStringLiteral("Users and Groups"), QStringLiteral("lusrmgr.msc"),
         QStringLiteral("Create and manage local user accounts and groups"), QStringLiteral("system-users"),
         QStringLiteral("User Accounts"), true,
         {QStringLiteral("users"), QStringLiteral("accounts"), QStringLiteral("groups"), QStringLiteral("password"),
          QStringLiteral("sudo"), QStringLiteral("netplwiz")},
         QString(), QString()},
        {QStringLiteral("servicemanager"), QStringLiteral("Services"), QStringLiteral("services.msc"),
         QStringLiteral("Start, stop and configure the system's services (systemd)"), QStringLiteral("preferences-system-services"),
         QStringLiteral("System and Security"), true,
         {QStringLiteral("services"), QStringLiteral("daemons"), QStringLiteral("systemd"), QStringLiteral("units"),
          QStringLiteral("systemctl"), QStringLiteral("startup")},
         QString(), QString()},
        {QStringLiteral("eventviewer"), QStringLiteral("Event Viewer"), QStringLiteral("eventvwr.msc"),
         QStringLiteral("The system's events: the systemd journal and the log files in /var/log"), QStringLiteral("utilities-log-viewer"),
         QStringLiteral("System and Security"), true,
         {QStringLiteral("events"), QStringLiteral("logs"), QStringLiteral("journal"), QStringLiteral("journalctl"),
          QStringLiteral("errors"), QStringLiteral("syslog")},
         QString(), QString()},
        {QStringLiteral("taskscheduler"), QStringLiteral("Task Scheduler"), QStringLiteral("taskschd.msc"),
         QStringLiteral("Scheduled tasks: systemd timers, cron jobs and anacron"), QStringLiteral("chronometer"),
         QStringLiteral("System and Security"), true,
         {QStringLiteral("tasks"), QStringLiteral("schedule"), QStringLiteral("cron"), QStringLiteral("crontab"),
          QStringLiteral("timers"), QStringLiteral("anacron"), QStringLiteral("jobs")},
         QString(), QString()},
        {QStringLiteral("configedit"), QStringLiteral("ConfigEdit"), QStringLiteral("regedit"),
         QStringLiteral("Every configuration file, in a tree like the registry's, with an editor for them"), QStringLiteral("configedit"),
         QStringLiteral("System and Security"), true,
         {QStringLiteral("registry"), QStringLiteral("regedit"), QStringLiteral("regedt32"), QStringLiteral("config"),
          QStringLiteral("configuration"), QStringLiteral("etc"), QStringLiteral("dotfiles"), QStringLiteral("settings"),
          QStringLiteral("editor")},
         QString(), QString()},
        {QString(), QStringLiteral("Appearance"), QStringLiteral("desk.cpl"),
         QStringLiteral("The look of these tools: the desktop's style or Fusion, the system's icons or their own"),
         QStringLiteral("preferences-desktop-theme"), QStringLiteral("Appearance and Personalization"), false,
         {QStringLiteral("appearance"), QStringLiteral("theme"), QStringLiteral("style"), QStringLiteral("fusion"),
          QStringLiteral("icons"), QStringLiteral("look"), QStringLiteral("personalization"), QStringLiteral("personalize")},
         QString(), QStringLiteral("appearance")},
    };
    return list;
}

const QList<Lcp::Folder> &Lcp::folders()
{
    // None for now: with six of seven tools administrative, a "Windows Tools"
    // folder would only repeat the list. To group tools, add a folder here
    // and name it in their Component::folder, e.g.
    //   {"windows-tools", "Windows Tools", "The administrative tools, together in one folder",
    //    "folder-development", "System and Security"}
    static const QList<Folder> list;
    return list;
}

const Lcp::Folder *Lcp::folder(const QString &id)
{
    for (const Folder &f : folders())
        if (f.id == id)
            return &f;
    return nullptr;
}

QList<const Lcp::Component *> Lcp::folderMembers(const QString &id)
{
    QList<const Component *> out;
    for (const Component &c : components())
        if (c.folder == id)
            out << &c;
    return out;
}

QStringList Lcp::categories()
{
    return {QStringLiteral("System and Security"), QStringLiteral("Network and Internet"), QStringLiteral("Hardware and Sound"),
            QStringLiteral("User Accounts"), QStringLiteral("Appearance and Personalization")};
}

QString Lcp::categoryDescription(const QString &category)
{
    if (category == QLatin1String("System and Security"))
        return QStringLiteral("Services, events, scheduled tasks, configuration");
    if (category == QLatin1String("Network and Internet"))
        return QStringLiteral("Network adapters and connections, the firewall, routing, DHCP and DNS");
    if (category == QLatin1String("Hardware and Sound"))
        return QStringLiteral("Devices and their drivers");
    if (category == QLatin1String("User Accounts"))
        return QStringLiteral("Local accounts, groups and passwords");
    if (category == QLatin1String("Appearance and Personalization"))
        return QStringLiteral("The style and the icons of these tools");
    return QString();
}

QString Lcp::categoryIcon(const QString &category)
{
    if (category == QLatin1String("System and Security"))
        return QStringLiteral("preferences-system");
    if (category == QLatin1String("Network and Internet"))
        return QStringLiteral("preferences-system-network");
    if (category == QLatin1String("Hardware and Sound"))
        return QStringLiteral("audio-card");
    if (category == QLatin1String("User Accounts"))
        return QStringLiteral("system-users");
    if (category == QLatin1String("Appearance and Personalization"))
        return QStringLiteral("preferences-desktop-theme");
    return QStringLiteral("preferences-other");
}
