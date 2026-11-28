# Device Manager for Linux

A Qt 6 work-alike of the Windows Device Manager: one hierarchical view of every
device in the machine, with a tabbed property sheet behind each node.

Part of [LinuxControlPanel](../README.md).

## Build

From the suite root, which is the normal way:

```sh
cd .. && ./build.sh
./Bin/linux-$(uname -m)/devicemanager
```

This component also configures on its own:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
cmake --build build -j
```

Either way the output lands in the suite's `Bin/linux-<arch>/`, with Qt bundled
alongside it unless `-DLCP_BUNDLE_QT=OFF` is passed — see
[Installer/README-portable.md](../Installer/README-portable.md).

Requires only **Qt6 Widgets + Concurrent**. No libudev, libpci or libusb
headers are needed.

## Where the data comes from

The important design decision: **the tree is built by walking `/sys/devices`,
not by merging the text output of `lspci`/`lsusb`/etc.**

Those tools all read sysfs themselves, and their output is flat — `lspci` cannot
tell you that a NIC hangs off a particular PCIe port, and nothing in `lsusb`'s
output relates a USB device to the xHCI controller that owns it. sysfs *is* the
hierarchy, so walking it gives the real "Devices by connection" topology for
free and keeps every bus in a single namespace instead of four unrelated ones.

| Data | Source |
|---|---|
| Device hierarchy, attributes, drivers, resources | `/sys/devices` walk (`DeviceScanner`) |
| Vendor / device / class names | `pci.ids`, `usb.ids`, `pnp.ids` from `hwdata`, parsed directly (`HwIds`) |
| Monitor make, model, size, modes | EDID decoder over `/sys/class/drm/*/edid` (`Edid`) |
| Machine, firmware, CPU, memory | `/sys/class/dmi/id`, `/proc/cpuinfo`, `/proc/meminfo` (`SystemProfile`) |
| IRQ assignments | `/proc/interrupts` |
| Deep per-device detail | `lspci -vvv`, `lsusb -v`, `udevadm`, `dmidecode`, `ethtool`, … run on demand |

External tools are **optional**. If one is missing, the Tools tab says so and
everything else still works.

## Views

Picked from the **View** dropdown in the toolbar, the View menu, or the
shortcut; all three stay in step.

| View | Shortcut | What it shows |
|---|---|---|
| Devices by type | `Ctrl+1` | Windows-style category folders (default) |
| Devices by connection | `Ctrl+2` | The true sysfs parent/child topology |
| Devices by bus | `Ctrl+3` | Grouped by kernel subsystem — Linux-specific |
| Resources by type | `Ctrl+4` | IRQ / memory / I/O ranges, sorted; reveals shared IRQs |

Other keys: `Ctrl+F` search, `F5` rescan, `Alt+Return` properties, `F3` jump to
the next device needing attention, `Ctrl+E` / `Ctrl+Shift+E` expand / collapse.

Search matches name, vendor, model, driver, module, modalias, sysfs path,
`vvvv:dddd` id pairs and `/dev` nodes. Space-separated terms are ANDed.

## Property sheet

Double-click any device:

- **General** — icon, name, device type, manufacturer, location, status
- **Details** — identification, hardware ID, modalias, sysfs paths, `/dev` nodes
- **Bus** — a decoder per bus: PCI link speed/width and BAR layout, USB
  descriptors and endpoints, block geometry and queue settings, network MAC and
  counters, input capability bitmasks decoded to `EV_*` names, CPU cache
  topology, EDID for monitors, hwmon readings scaled to °C/V/rpm/W, battery
  health as a share of design capacity
- **Driver** — bound driver, backing module, version, refcount, live module
  parameters from `/sys/module/*/parameters`
- **Resources** — decoded BARs with flags, IRQs including MSI/MSI-X vectors,
  matching `/proc/interrupts` lines, IOMMU group and its members
- **Power** — runtime PM state and wakeup sources
- **Topology** — parent, children, and the full connection path
- **sysfs** — every readable attribute, symlink and sub-object
- **Tools** — the raw external commands, scoped to this device

## "Needing attention"

A device is flagged (yellow `!`, `F3` to walk them) only when it sits on a bus
where a driver binding is genuinely expected — PCI non-bridge functions, USB
devices and interfaces, virtio, HID, SPI, MMC, serio, and SCSI logical units.

ACPI namespace objects, platform devices, kernel class devices (`net/eth0`,
`block/sda`), I2C adapters and SCSI host/target containers never bind drivers by
design, so they are reported as informational rather than broken. Getting this
wrong is why a naive implementation reports hundreds of phantom problems.

## Hidden devices

`View → Show hidden devices` reveals kernel plumbing that is filtered out by
default: per-CPU `msr`/`cpuid`/`machinecheck` interfaces, memory hot-plug
blocks, USB endpoint and port pseudo-devices, `workqueue`/`bdi` bookkeeping,
virtual TTYs, the `serial-base` layer, input `/dev`-node objects (`event0`,
`mouse0`), and the `/sys/devices/virtual` subtree.

The 8250 driver registers a fixed array of serial ports whether the hardware
exists or not; unpopulated ones (zero I/O address and zero UART clock) are
hidden so the real ports stay visible.

## Command line

```sh
devicemanager --report              # full plain-text report to stdout
devicemanager --report --html       # same as HTML (light/dark aware)
devicemanager --report --all        # include hidden plumbing devices
```

Useful for diffing a machine's hardware over time or attaching to a bug report.
`File → Export report…` does the same from the GUI.

## Running as root

Everything works unprivileged. Running as root additionally exposes DMI serials
and UUIDs, full PCI capability decoding in `lspci`, `dmidecode` (the only source
of per-DIMM memory detail), SMART data, and `i2cdetect` bus scans. The About box
lists what is currently available.

**File → Restart as root** does it from the GUI, like "Run as administrator":
it starts Device Manager again through `pkexec` (polkit asks for the password)
and closes this window once the root one is up -- not before, so a cancelled or
refused authentication leaves the window open and says so in the status bar.
The root window's title ends in "(root)". `pkexec` starts its program with an
empty environment, so the display (`DISPLAY`/`XAUTHORITY`, or `WAYLAND_DISPLAY`
by its full path) and the desktop session variables are handed over, and the
root window wears the same theme. The two instances talk through a file the root
one creates in the user's private temporary folder (the hidden
`--elevated-ready` option). Disabled when already root or without `pkexec`.

## Layout

```
src/core/     DeviceScanner, Classifier, HwIds, Edid, SystemProfile,
              ToolRunner, Report — no Qt Widgets dependency
src/model/    TreeItem, TreeBuilder (the four arrangements),
              DeviceTreeModel, DeviceFilterProxy
src/ui/       MainWindow, PropertiesDialog, PropertyTable,
              TextOutputPane, DeviceSummaryPane, IconProvider
```

Icons come from the desktop's freedesktop theme where a name is a reliable
semantic match, and are otherwise painted at runtime, so there are no asset
files and the app looks correct on a bare window manager.

## Notes and limits

- Enumeration never reads binary blobs (`config`, `rom`, `vpd`) or
  side-effecting attributes (`remove`, `rescan`, `reset`, `bind`). The app is
  strictly read-only; it will not enable, disable or unbind anything.
- `/sys/block/*/size` is always in 512-byte units regardless of
  `logical_block_size`; scaling it by the latter over-reports capacity.
- procfs files report a size of 0, so they must be read whole rather than
  streamed — `QFile::atEnd()` is immediately true for them.
- The scan (~700 devices, ~230 ms here) runs on a worker thread via
  `QtConcurrent`, so the UI stays responsive; external tools are separate async
  `QProcess` runs started only when the Tools tab is opened.
