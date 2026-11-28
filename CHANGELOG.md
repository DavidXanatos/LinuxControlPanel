# Changelog

All notable changes to LinuxControlPanel are listed here, newest first.

## [Unreleased]

### Added

- **Router and Firewall** (`router`, `wf.msc`): what WinBox does for a
  router, for Linux.
  - Firewall on nftables: Windows Firewall's overview (incoming, routed and
    outgoing traffic allowed or blocked unless a rule allows it, ping,
    routing, internet sharing, allowing a port); Filter, NAT, Mangle and Raw
    rules of every table in WinBox's columns, with a rule window that shows
    the nft text as it is built; address lists, live connections (read over
    netlink, no tool needed), and the tables with their chains and policies.
  - LinuxCP keeps its own table (`inet linuxcp`), loaded at boot by its own
    service; other programs' tables are changed in place by rule handle,
    and rules or whole tables can be taken over.
  - Interfaces with live rates; VLAN, bridge, bond, dummy and WireGuard
    interfaces; addresses, routes and policy rules; ARP; DHCP client; DHCP
    server and DNS through a dnsmasq of its own; sysctl settings; queues
    (cake, tbf, fq_codel); ping, traceroute and DNS lookup; a log of every
    change. Network settings are kept by NetworkManager.
  - Safe Mode: changes undo themselves after a countdown unless kept, by a
    script that runs even if the window is gone.
- **Control Panel**: the Appearance applet (`desk.cpl`) in a new category,
  Appearance and Personalization: the style of all the tools, the
  desktop's own or Qt's Fusion, and their icons, the system's icon theme or
  the suite's own. It applies to the Control Panel at once and to each tool
  at its next start, also when run as root.
- **Built-in icons**: the icon theme `linuxcp`, one 50x50 icon in the
  Windows look for each of the 122 icons the tools use, drawn by a small
  generator program (`Common/icons/generator`) and compiled into every tool.

### Fixed

- Restart as root failed where the session sets no `XAUTHORITY` (Raspberry
  Pi OS and other X11 logins): the root instance looked for root's own
  `~/.Xauthority`, could not open the display, and the failure read as a
  refused authentication. The user's `~/.Xauthority` is now handed over,
  with the same session variables RootCommander passes. A failure now says
  whether authentication was cancelled, not authorised, or the root
  instance itself did not start.

## [1.0.1] - 2026-11-28

### Added

- **Control Panel** (`controlpanel`): the start window for the suite.
  - Category view as Windows draws it: System and Security, Network and
    Internet, Hardware and Sound, User Accounts. Each category page lists its
    tools with what they do and their Windows names.
  - Large and small icon views of all items; Back, Forward and Up; an address
    bar.
  - Search over titles, descriptions, keywords and Windows names. Typing a
    Windows name (`devmgmt.msc`, `eventvwr.msc`, `services.msc`,
    `lusrmgr.msc`, `taskschd.msc`, `ncpa.cpl`, `regedit`) starts the tool,
    and so does `controlpanel services.msc` on the command line.
  - File > Add Tools to Start Menu creates desktop entries for the Control
    Panel and each tool in `~/.local/share/applications` (`linuxcp-*.desktop`).
    Remove takes exactly those out again.
- **Event Viewer** (`eventviewer`): the systemd journal and the classic log
  files.
  - System Logs, Services, Applications, Boots, the log files in `/var/log`,
    and saved Custom Views.
  - The newest events first, a page at a time, with Follow for live events.
  - Levels use Event Viewer's names; a details pane shows every field.
  - Filter Current Log, a search box, and Save Filter as Custom View.
  - Save events as text, CSV or JSON lines.
  - A banner explains when the user can see only their own events.
- **Services** (`servicemanager`): systemd services, system-wide or of the
  user's session.
  - Status and Startup Type in Windows' words (Automatic, Manual, Disabled,
    Static), with filters and a search box.
  - Start, Stop, Restart, Reload and changing the startup type.
  - A Properties dialog with General, Dependencies, Log and Unit File.
  - Changes go through systemctl and polkit, so the program itself stays
    unprivileged.
- **Local Users and Groups** (`usermanager`): every local user and group,
  with status, membership and last login.
  - Create, edit, rename, lock, delete and set passwords.
  - Done through useradd, usermod, userdel, groupadd, groupmod, groupdel,
    gpasswd, chpasswd and chage. Passwords never appear on a command line.
  - Safeguards for root, for the account running the program, and for
    leaving sudo/wheel.
- **Task Scheduler** (`taskscheduler`): systemd timers, crontabs, `/etc/cron.d`,
  the periodic cron folders and anacron in one library.
  - Triggers are described in words, with the next runs, the last result and
    the history.
  - Create a task as a cron job or a systemd timer, using presets or an
    expression.
  - Run, Enable/Disable and Delete. Packages' own files are only switched on
    or off, never rewritten.
- **Network Settings** (`networksettings`): Network Connections for
  NetworkManager.
  - Adapters with status, addresses and live activity.
  - Saved connections with Properties for IPv4/IPv6, DNS and Ethernet; an
    active link gets the changes live.
  - Wi-Fi scan and connect, host name and DNS, and a troubleshooter.
  - Before cutting off the connection that carries the default route, it
    asks first.
- **ConfigEdit** (`configedit`): a registry-editor-style browser and editor
  for configuration files.
  - Hives: Current User, System (`/etc`, boot loader, `/usr/local/etc`),
    Defaults (packages' read-only configuration in `/usr/lib` and
    `/usr/share`), and Users.
  - Two views: Package Lists (default), which shows what dpkg/ucf, RPM or
    pacman declare plus a few strict rules; and Broad Search, which uses a
    heuristic that may show too much.
  - Each `/etc` file is marked from the package database as unchanged,
    changed since installation, made on this machine, or a package's
    non-configuration file.
  - Defaults can be customized: a systemd drop-in override, a copy to `/etc`,
    or a per-user copy of a desktop entry.
  - The editor has highlighting for common config formats, find and replace,
    find in all files, and go to line.
  - Saving keeps encoding, BOM, line endings, mode and owner. sudoers is
    checked by visudo; JSON, XML, fstab and sshd_config are validated. After
    saving it offers the matching reload.
- **Common** (`lcp_common`): one shared library replacing the copies each
  tool had.
  - Restart as root and the elevation helpers.
  - Application setup, including an icon-theme fallback for root windows and
    bare X servers.
  - The Help menu, the information banner, and the list of components the
    Control Panel shows.
- Every tool has File > Restart as root (pkexec, closing only once the root
  window is up) and the Help menu: Visit website (xanasoft.com), About Qt,
  About <tool>.

### Changed

- **Device Manager**:
  - The four grouping buttons are now a single View dropdown, kept in step
    with the View menu.
  - Added File > Restart as root.
  - The Help menu follows the suite's order.
- Desktop entries carry exactly one main category each (System or Settings),
  so no tool shows up twice in the menu.
- The suite also needs Qt Network (for address checks in Network Settings).

### Fixed

- Line endings and executable bits of `build.sh` and
  `Installer/deploy-linux.sh` in SVN checkouts.

## [1.0.0] - 2026-07-26

Initial release.

### Added

- **Device Manager** (`devicemanager`): a Qt 6 version of the Windows Device
  Manager.
  - One tree of every device in the machine, built by walking `/sys/devices`
    rather than merging `lspci`/`lsusb` output.
  - Views: Devices by type, Devices by connection, Devices by bus, and
    Resources by type.
  - Vendor and device names from `hwdata`, monitors decoded from EDID, and
    machine, firmware, CPU and memory details.
  - A tabbed property sheet for each device: General, Details, a bus-specific
    decoder, Driver, Resources, Power, Topology, sysfs and Tools. The Tools
    tab runs `lspci`, `lsusb`, `udevadm` and similar tools on demand.
  - Search, jump to devices needing attention, and a text report
    (`--report`).
- **Portable build**:
  - The umbrella CMake project builds every component into one
    `Bin/linux-<arch>` that shares a bundled Qt, and each component also
    builds standalone.
  - `Installer/deploy-linux.sh` bundles Qt, the GCC runtime and the xcb-util
    libraries, with DT_RPATH, so the result runs without a wrapper script.
  - A GitHub Actions workflow builds x86_64 and aarch64 tarballs on Ubuntu
    22.04 and checks that they need no newer glibc than 2.36 (Debian 12,
    Raspberry Pi OS).
