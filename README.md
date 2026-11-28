# LinuxControlPanel

A classic Windows inspired Control Panel for Linux, exposing both common and
advanced system configuration options through a unified interface.

## Components

| Component | Status | Description |
|---|---|---|
| [DeviceManager](DeviceManager/) | working | A Device Manager work-alike: one hierarchical view of every device in the machine, built from `/sys/devices`, with a tabbed property sheet behind each node. |
| [EventViewer](EventViewer/) | working | An Event Viewer work-alike: the systemd journal by log, service, program and boot -- newest first, filterable, live -- plus the text logs in `/var/log`. |
| [ServiceManager](ServiceManager/) | working | A Services work-alike: every systemd service with Windows' status and startup type, to start, stop, restart, reload and enable, disable or mask -- through polkit, no root needed. |
| [UserManager](UserManager/) | working | A Local Users and Groups work-alike: accounts and groups to create, edit (rename, groups, shell, home, lock, expiry, password rules) and delete, through the shadow tools. |
| [TaskScheduler](TaskScheduler/) | working | A Task Scheduler work-alike: systemd timers, crontabs, the periodic scripts and anacron in one library, with triggers in words and the next runs; create cron jobs and timers. |
| [NetworkSettings](NetworkSettings/) | working | A Network Connections work-alike for NetworkManager: adapters with status and live activity, connection properties (IPv4/IPv6, DNS, MTU, MAC), Wi-Fi, computer name, troubleshooter. |
| [ConfigEdit](ConfigEdit/) | working | A registry editor for Linux: every configuration file (/etc, hidden settings in the home folder) in a tree, edited with highlighting, find/replace, find in all files, and careful saving (owner, links, encoding kept; sudoers checked by visudo). |
| [Router](Router/) | working | WinBox for Linux: the firewall (nftables -- LinuxCP's own table and every other program's, Windows Firewall's overview, Filter/NAT/Mangle/Raw rules, address lists, live connections), interfaces with VLANs, bridges, bonds and WireGuard, addresses, routes and policy routing, DHCP client and server, DNS, queues, ping/traceroute -- kept by NetworkManager and boot services, with Safe Mode. |
| [ControlPanel](ControlPanel/) | working | The Control Panel itself: the tools by category or as icons, search -- also by Windows names (`services.msc`, `regedit`, `ncpa.cpl`) -- File → Add Tools to Start Menu, and Appearance (`desk.cpl`): native or Fusion style, system or built-in icons. |
| [Common](Common/) | library | What the tools share: Restart as root, the desktop user behind pkexec, the Help menu, the look (style and icons), the information bar, the list of tools, and the suite's own icons. |

## Build

```sh
./build.sh
./Bin/linux-$(uname -m)/devicemanager
./Bin/linux-$(uname -m)/eventviewer
./Bin/linux-$(uname -m)/servicemanager
./Bin/linux-$(uname -m)/usermanager
./Bin/linux-$(uname -m)/taskscheduler
./Bin/linux-$(uname -m)/networksettings
./Bin/linux-$(uname -m)/configedit
./Bin/linux-$(uname -m)/controlpanel
```

`build.sh` finds Qt under `~/Qt/6.x/{gcc_64,gcc_arm64}`; override with `QT_DIR`,
`CMAKE`, `NINJA`, `BUILD_DIR`, `BUILD_TYPE` or `BUNDLE_QT`. Plain CMake works
too:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
cmake --build build -j
```

Requires **Qt 6.5+ (Widgets, Concurrent)** and nothing else — no libudev,
libpci or libusb headers. Each component also configures standalone:

```sh
cmake -S DeviceManager -B build
cmake -S EventViewer -B build-ev
cmake -S ServiceManager -B build-sm
cmake -S UserManager -B build-um
cmake -S TaskScheduler -B build-ts
cmake -S NetworkSettings -B build-ns
cmake -S ConfigEdit -B build-ce
cmake -S ControlPanel -B build-cp
```

Everything lands in `Bin/linux-<arch>/`, so several components share one copy of
the bundled Qt.

## Portable builds

By default (`-DLCP_BUNDLE_QT=ON`) the build copies Qt and the handful of
libraries that cannot be relied upon into `Bin/linux-<arch>/`, producing a
directory that runs on any reasonably current distribution with no wrapper
script and no `LD_LIBRARY_PATH`. See
[Installer/README-portable.md](Installer/README-portable.md) for how that works
and — more importantly — why the *build host* rather than the bundle decides the
oldest system the result will start on.

`BUNDLE_QT=OFF ./build.sh` links against the system or SDK Qt instead, which is
usually what you want while developing.

## Releases

`.github/workflows/linux.yml` (run manually via **Actions → Linux → Run
workflow**) produces one tarball per architecture:

- `LinuxControlPanel_linux_x86_64`
- `LinuxControlPanel_linux_aarch64` — runs on a Raspberry Pi

Both are built on Ubuntu 22.04 so the glibc floor stays at 2.35, below the 2.36
of Raspberry Pi OS and Debian 12. The workflow asserts that floor, checks the
bundle resolves only against itself, and runs the binary before uploading.
