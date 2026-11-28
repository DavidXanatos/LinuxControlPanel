# Network Settings

A Windows Network Connections (`ncpa.cpl`) work-alike for NetworkManager: the
adapters with their status, the saved connections with their properties,
Wi-Fi, the computer name, and a troubleshooter.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/networksettings
```

Everything goes through `nmcli`, so NetworkManager's polkit rules decide who
may change what -- on a desktop that is usually the logged-in user, without
root. Only when NetworkManager says no (`settings.modify.system`) a bar offers
**Restart as root**.

## Pages

| Page | Content |
|---|---|
| Network Adapters | name, status in Windows' words (Connected, Network cable unplugged, Not managed), connection, type, speed, IPv4 address, MAC, device; below the adapter's status -- addresses with mask, gateway, DNS, DHCP server and lease, IPv6, MTU, device, driver, firmware -- and its activity (bytes, packets, current rate, every second) |
| Saved Connections | every profile: type, the adapter it is tied to, where it is active, connects automatically, last used |
| Wi-Fi | only with a Wi-Fi adapter: the networks with signal, security, channel; Connect asks for the key unless the network is open or already saved |
| Host Name and DNS | the computer name (`hostnamectl`, asks for the password), networking on/off, the DNS servers in use, the troubleshooter |

## Properties

| Tab | Settings |
|---|---|
| General | name, connect using (an adapter or any), connect automatically, priority |
| IPv4 / IPv6 | obtain automatically (DHCP; IPv6 also DHCPv6 only), use the following addresses (`192.168.1.20/24` or `192.168.1.20 255.255.255.0`, one per line), link-local, shared, disabled; gateway; the network's DNS servers or your own; search domains; metric; never the default route |
| Ethernet | MTU, MAC address (the adapter's own, permanent, random, stable per network, or typed) |

Only what differs from the profile is sent (`nmcli connection modify`), so
opening and confirming changes nothing. An active connection gets the new
settings at once with `nmcli device reapply` -- the link stays up; when a
change cannot be applied live, it is saved and a reconnect is offered.

**The internet connection is protected:** disconnecting the adapter that
carries the default route, changing its addresses, switching it to another
profile, deleting its profile or turning networking off asks first -- remote
sessions (VNC, SSH) over it would drop.

New Connection creates an Ethernet profile for an adapter (or any) and opens
its properties. A Wi-Fi key reaches nmcli in a private temporary file
(`passwd-file`), never on its command line.

## Troubleshooter

Step by step, stopping where a later step depends on an earlier one: adapter
managed, link, connection, IP address, default gateway (ping), name resolution
(the system's resolver, `deb.debian.org`), internet (NetworkManager's own
connectivity check).

## Layout

```
src/core/   Nm (nmcli: reading, changes, Wi-Fi, counters, diagnosis)
src/ui/     MainWindow, ConnectionDialog, RootRestart
```
