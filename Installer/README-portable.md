# Portable Linux builds

The goal is one binary per architecture that runs across a wide range of
distributions, rather than a separate build per distro and per distro version.
Two independent things decide whether that works.

## 1. Libraries the target may not have — solved by bundling

Handled automatically by `deploy-linux.sh`, which runs as a post-build step, so
`Bin/linux-<arch>` is always a self-contained directory:

```
devicemanager           RPATH $ORIGIN/lib
qt.conf                 points Qt at ./plugins
lib/                    Qt, ICU, libstdc++, xcb-util, …
plugins/platforms/      libqxcb.so, libqwayland.so, libqoffscreen.so
plugins/imageformats/   …
```

`$ORIGIN` is expanded by the loader to the directory holding the executable, so
the bundle works from wherever it is unpacked — no wrapper script, no
`LD_LIBRARY_PATH`.

Two details that are easy to get wrong:

- **The layout mirrors Qt's own on purpose.** Qt's libraries are built with
  `RUNPATH $ORIGIN` and its plugins with `$ORIGIN/../../lib`. Keeping `lib/` and
  `plugins/` as siblings means every relative path already resolves, so nothing
  has to be rewritten after copying and `patchelf` is not needed.

- **`DT_RPATH`, not `DT_RUNPATH`** (`-Wl,--disable-new-dtags`). `DT_RUNPATH`
  applies only to the object carrying it, while `DT_RPATH` is inherited down the
  dependency chain. Several bundled libraries depend on other bundled libraries
  and carry no search path of their own — `libxkbcommon-x11`→`libxkbcommon`,
  `libxcb-image`→`libxcb-util`. With `DT_RUNPATH` those resolve from the system
  instead, and the bundle turns out to be incomplete only on a machine that
  lacks them.

What is deliberately **not** bundled, because shipping our own copy is how you
get a binary that starts but renders nothing, or that misses security fixes:
glibc, the OpenGL/X11 client stack, glib/gio, D-Bus, systemd, fontconfig,
freetype — and OpenSSL, which should always be the system's patched build.

Unlike some tools, nothing in this suite talks to the display server directly —
only to Qt — so the native Wayland plugin is shipped alongside xcb rather than
being left out. Qt renamed it in 6.9 (`libqwayland-generic`/`-egl` became a
single `libqwayland`), so both spellings are listed and whichever is absent is
skipped.

## 2. The glibc floor — only solved by the build host

This is the part bundling cannot fix. A binary's minimum glibc is fixed by the
glibc it was **compiled and linked against**. Copying a newer library into the
bundle does not lower it — it *raises* it, because the floor is the highest
requirement across every shipped object, not just the executable.

The build reports this on every run:

```
deploy-linux: glibc floor - Qt needs 2.34, this bundle needs 2.38
deploy-linux: the following raise it above Qt's own requirement:
deploy-linux:     libstdc++.so.6 needs glibc 2.38
```

A build made on a current developer machine will show a high floor like that and
is fine for local use — it simply is not the artifact to ship.

### Target floors

| Distribution | glibc |
|---|---|
| Ubuntu 22.04 | 2.35 |
| Debian 12 / **Raspberry Pi OS (bookworm)** | 2.36 |
| Ubuntu 24.04 | 2.39 |

CI therefore builds on **ubuntu-22.04** for both architectures, giving 2.35 —
under the 2.36 Raspberry Pi needs. `.github/workflows/linux.yml` enforces this
with a `MAX_GLIBC` check rather than trusting it, so a runner image change
cannot quietly drop Pi and Debian 12 support.

Building on 24.04 would raise the floor to 2.39 and the aarch64 tarball would
then refuse to start on a Pi, which is the entire reason for pinning the older
image.

## 3. Which Qt, and why they differ per architecture

Qt builds its official packages on a deliberately old base so the result runs
widely — but that only held for x86_64:

| Qt | arch | built on | consequence |
|---|---|---|---|
| 6.8.3 | x86_64 | RHEL 8.10 | `moc` needs glibc 2.28 |
| 6.11.1 | x86_64 | RHEL 9.6 | `moc` needs glibc 2.34 |
| 6.7.3 | aarch64 | Debian 11.6 | `moc` 2.28, `libQt6Core` 2.30 |
| 6.8.0+ | aarch64 | Ubuntu 24.04 | `moc` needs 2.38 — will not run on the 22.04 runner |

From 6.8.0 every aarch64 release is built on Ubuntu 24.04, so its `moc` fails on
the 22.04 runner with `libc.so.6: version GLIBC_2.38 not found`. Only the
*tools* are too new — the libraries need just 2.35 — but a code generator that
cannot run is fatal. 6.7.3 is therefore the newest official aarch64 build usable
here, and it is comfortably above the project's Qt 6.5 minimum.

If Qt ever publishes an aarch64 build on an older base again, raise the pin in
the workflow and delete this table.

## Building locally

```sh
./build.sh                  # bundles Qt, output in Bin/linux-<arch>
BUNDLE_QT=OFF ./build.sh    # link against the system/SDK Qt instead
```

To check a bundle is genuinely self-contained — no unresolved libraries, and
nothing resolving back to the build machine's Qt:

```sh
cd Bin/linux-x86_64
env -u LD_LIBRARY_PATH ldd ./devicemanager | grep -E 'not found|/Qt/'
```

Both greps should come back empty. The workflow runs the same check before it
uploads anything.
