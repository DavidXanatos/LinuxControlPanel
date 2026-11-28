# Router and Firewall

What MikroTik's WinBox is for a router, for a Linux machine: the firewall,
NAT, interfaces, addresses, routes, DHCP, DNS and queues in one window —
with WinBox's menu on the left and its Safe Mode. Windows' names find it in
the Control Panel too (`wf.msc`, `firewall.cpl`).

Part of [LinuxControlPanel](../README.md). Needs root for nearly everything
(File → Restart as root); as a user it shows the network, not the firewall.

```sh
cd .. && ./build.sh
sudo ./Bin/linux-$(uname -m)/router            # or Restart as root from the window
./Bin/linux-$(uname -m)/router --page "NAT"     # opens at a page
```

## Pages

| Menu | What |
|---|---|
| Firewall › Overview | Windows Defender Firewall's front page: LinuxCP's firewall on/off; incoming, routed and outgoing traffic each *allowed* or *blocked unless a rule allows it* (replies to allowed connections, loopback and — optionally — ping and ICMP errors still pass); routing on/off; internet sharing (masquerade through an interface); allowing a port; the other programs' tables |
| Firewall › Filter Rules, NAT, Mangle, Raw | The rules of **every** table, as WinBox lists them: chain, action, addresses, protocol, ports, interfaces, bytes, packets, comment. Add, Edit, Remove, Enable/Disable, Up/Down, Copy, Take Over, Reset Counters; a table filter |
| Firewall › Address Lists | nftables sets: LinuxCP's own (with entries that expire) and every other table's; what rules add while running shows as *dynamic* |
| Firewall › Connections | The connection tracking table, live (every 2 s), with NAT'd replies; Remove makes a connection be judged again |
| Firewall › Tables | Every table, who made it (LinuxCP, nftables.conf, iptables-nft, NetworkManager, Docker, libvirt, firewalld), its chains with hook, priority and policy, as text; **Keep at Boot** takes a table over, Delete Table, Chain Policy; iptables-legacy rules, read only |
| Interfaces | Every link with status, MTU, MAC, port-of / parent and live Rx/Tx rates; Add VLAN, Bridge, Bonding, Dummy, WireGuard (or import a `.conf`), a port of a bridge or bond; Enable/Disable; MTU |
| IP › Addresses | With their network and where they come from: static and kept by NetworkManager, DHCP/autoconf, link-local, live only |
| IP › Routes | Routes of all tables (connected, dynamic, static) and policy rules (`ip rule`); blackhole, unreachable, prohibit |
| IP › ARP / Neighbors | The neighbour table; static entries (live) |
| IP › DHCP Client | NetworkManager's DHCP leases: address, gateway, DNS, server, lease time; add, remove, renew |
| IP › DHCP Server | Servers per interface (pool, lease time, gateway, DNS, domain — suggested from the interface's address), the leases, static leases (Make Static) |
| IP › DNS | DNS server and cache: upstream servers, remote requests, cache size, local domain (DHCP clients become `laptop.lan`), static entries (A/AAAA/CNAME) |
| IP › Settings | Forwarding, rp_filter, redirects, SYN cookies, conntrack table size (sysctl) |
| Queues | A bandwidth limit per interface: cake, tbf or fq_codel |
| Tools | Ping, Traceroute, DNS Lookup |
| Log | Every change made from the window, as the command it ran |

## The firewall: whose rules

nftables lets every program have tables of its own, and every table's
chains see each packet (by priority; any of them can drop it). So:

- **LinuxCP's rules** are in the table `inet linuxcp`. That is where new
  rules go. It is kept in `/etc/linuxcp/router/firewall.json` — rules,
  disabled ones too, address lists, the Overview's settings — and loaded as
  one script that replaces the table whole, after `nft -c` checked it. The
  script is saved to `/etc/linuxcp/router/firewall.nft` and loaded at boot
  by `linuxcp-firewall.service` (after `nftables.service`): no distribution
  file is changed. Turning the firewall off removes the table and the boot
  service, and keeps the rules.
- **Everyone else's rules** are shown and can be changed in place — edited,
  removed, added to, their chain policies set — through nft by rule handle.
  Such changes are live: the program that made the table may make it again
  at its next start. **Take Over** moves rules into LinuxCP's table (where
  they can also be disabled); **Keep at Boot** takes a whole table over:
  LinuxCP saves it as it is, with every later change, into its boot file.
- iptables-nft rules are nftables tables (`ip filter`, `ip nat`, ...) and
  appear like any other; iptables-legacy rules are shown read only.

The rule window has WinBox's tabs (General, Advanced, Action) and shows the
rule as nftables text while it is built; *Edit the rule as text* takes any
nft expression. What has no field of its own is kept as written, so other
programs' rules survive being edited.

## Safe Mode

**Safe Mode** (toolbar) makes every change undo itself unless it is kept in
time (30 s to 10 min, Safe Mode › Undo After): a rule that cuts off the
connection to this machine takes itself back. When it starts it takes the
whole ruleset; each change then backs up the files it writes and notes the
commands that reverse it (`nmcli`, `ip`, `sysctl`, `systemctl`). All of that
is a script in `/run/linuxcp`, run by a detached `sleep N; sh script` — not
by the window — so it runs even if the window, or the connection to it, is
gone. **Keep** keeps what was done; **Undo Now** undoes it at once.

## Where things are kept

| What | Where |
|---|---|
| Interfaces (VLAN, bridge, bond, dummy, WireGuard), addresses, routes, DHCP client, MTU | NetworkManager profiles (`nmcli connection modify`, then `nmcli device reapply`). Interfaces without a profile are changed live only, and the page says so |
| LinuxCP's firewall, taken-over tables | `/etc/linuxcp/router/firewall.{json,nft}`, `linuxcp-firewall.service` |
| DHCP server, DNS | `/etc/linuxcp/router/dhcp-dns.json` → `dnsmasq.conf` (checked with `dnsmasq --test`), `linuxcp-dnsmasq.service`; leases in `/var/lib/linuxcp/dnsmasq.leases`. Its own dnsmasq with `bind-dynamic`, apart from the ones NetworkManager starts for shared connections |
| Sysctl settings | `/etc/sysctl.d/90-linuxcp-router.conf` |
| Queues | `/etc/linuxcp/router/queues.{json,sh}`, `linuxcp-queues.service` |

## Test mode

`LCP_ROUTER_ROOT=<folder>` puts every file it writes below that folder and
runs no `systemctl` and no `nmcli` change (they are logged). nft, ip, tc
and sysctl act on the network namespace the program runs in — so in one of
its own it touches nothing of the machine:

```sh
sudo unshare -n sh -c 'ip link set lo up; ip link add lan0 type veth peer name wan0; \
    ip addr add 192.168.88.1/24 dev lan0; ip link set lan0 up; ip link set wan0 up; \
    LCP_ROUTER_ROOT=/tmp/rt DISPLAY=$DISPLAY ./Bin/linux-x86_64/router'
```

## Layout

```
src/core/  Cmd (running tools, the log, test mode), Rule (a rule <-> nft text),
           Nft (the ruleset; changes by handle), Firewall (LinuxCP's table),
           Net (ip/tc/sysctl), NmCfg (NetworkManager profiles), Dnsmasq,
           Conntrack (ctnetlink, without the conntrack tool), SafeMode
src/ui/    MainWindow, Context (shared state, changes through Safe Mode),
           Widgets (page and form helpers), RuleDialog, FirewallPages,
           NetworkPages, ServicePages, ToolPages
```

Requires Qt Widgets and Network; at run time `nft`, `ip`, `tc`, `nmcli`
and `dnsmasq` (Debian: nftables, iproute2, network-manager, dnsmasq-base).
WireGuard keys are made with `wg genkey` when wireguard-tools is there.
