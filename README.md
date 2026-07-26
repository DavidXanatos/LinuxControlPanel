# LinuxControlPanel

A classic Windows inspired Control Panel for Linux, exposing both common and
advanced system configuration options through a unified interface.

## Components

| Component | Status | Description |
|---|---|---|
| [DeviceManager](DeviceManager/) | working | A Device Manager work-alike: one hierarchical view of every device in the machine, built from `/sys/devices`, with a tabbed property sheet behind each node. |

## Build

```sh
./build.sh
./Bin/linux-$(uname -m)/devicemanager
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
