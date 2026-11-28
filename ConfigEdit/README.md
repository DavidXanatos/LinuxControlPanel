# ConfigEdit

The registry editor Linux never had -- because Linux keeps its settings in
files. A tree on the left leads to every configuration file, and only to
them; the file opens on the right in an editor made for configuration.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/configedit [file] [--line n]
```

## The tree

Under **Computer**, like regedit's hives:

| Node | regedit | What is in it |
|---|---|---|
| Current User (*name*) | HKEY_CURRENT_USER | your home's hidden entries: dotfiles, and in `~/.config` (and folders named `config`, `etc`, `*.d`, `.ssh`) every text file; elsewhere files whose name says configuration (`*.conf`, `*.ini`, `*rc`, `*.json`, `*.yaml`, `*.toml`, `*.xml`, `*.desktop`, systemd units, `config`, `settings`, ...). Also when running as root it is the desktop user's home. |
| System | HKEY_LOCAL_MACHINE | `/etc` (every text file); `/boot` -- the boot loader's `grub.cfg`, `custom.cfg`, `grubenv`, systemd-boot's `loader`; `/usr/local/etc` (software built on this machine); `/var/spool/cron` (the users' crontabs, root only) |
| Defaults (packages, read-only) | | the packages' own configuration -- see below |
| Users | HKEY_USERS | you again under your name, as Windows lists the hive behind HKEY_CURRENT_USER there too; as root every other account's home (root's and the people's) |
| Added folders | | File → Add Folder to Tree: every text file |

A node with nothing in it is left out. The hives start collapsed, Current
User opened one level; the last open file is reopened and shown.

## Package defaults

Modern packages keep their own configuration in `/usr/lib` and `/usr/share`
and leave `/etc` to the administrator: a file of the same name in `/etc`
overrides theirs, and systemd units also take drop-ins. ConfigEdit shows them
under **Defaults**, read-only -- an update of the package replaces them, so a
change there would be lost:

systemd units (system, user, network, presets, journald/logind drop-ins),
sysctl.d, tmpfiles.d, sysusers.d, modprobe.d, modules-load.d, binfmt.d,
environment.d, udev rules, NetworkManager conf.d, SDDM conf.d, os-release,
X11 xorg.conf.d, polkit rules and actions, D-Bus configuration and policies,
start-menu entries (`/usr/share/applications`), session entries, fontconfig's
available settings.

| Package default | Customized by | Button |
|---|---|---|
| `/usr/lib/systemd/system/x.service` | `/etc/systemd/system/x.service.d/override.conf` -- only the settings written there change (as `systemctl edit`) | Add Drop-in Override (opens with the unit's text commented below, to copy from) |
| | `/etc/systemd/system/x.service` -- a full copy, replacing the unit (asks first: later package fixes no longer apply) | Customize in /etc |
| `/usr/lib/<x>.d/...`, `/usr/share/X11/...`, `/usr/share/polkit-1/rules.d/...`, `/usr/share/dbus-1/*.d/...`, `/usr/share/fontconfig/conf.avail/...` | the same name in `/etc` | Customize in /etc |
| `/usr/share/applications/x.desktop` | `~/.local/share/applications/x.desktop` (yours, also when made as root) | Customize for me |

A customized default shows in italics, its tooltip and bar naming the file
that counts, with a button to open it; the customization shows the default
it overrides, with **Open Package Default**. Symlinks in `/etc` that only
switch a default on (fontconfig's `conf.d`, unit aliases) are named as such.
systemd's `*.wants` / `*.requires` folders are not shown: they hold
enablement links to the units, and saving through one would write the
package's file.

After saving, what needs telling is offered: `systemctl daemon-reload` for
units and drop-ins, `udevadm control --reload` for udev rules, `sysctl
--system` for sysctl settings, `update-grub` for `/etc/default/grub` and
`/etc/grub.d`. `grub.cfg` itself is marked as generated, with a button to
`/etc/default/grub`.

## Which files count: two modes (View menu)

Linux has no mark for "this is a configuration file". ConfigEdit has two ways
of deciding, switchable in the View menu:

**Configuration Files (Package Lists)** -- the default, and sure:

- in `/etc`: what the package manager declares as configuration -- dpkg's
  *conffiles* and the files package scripts set up through ucf (Debian,
  Ubuntu), RPM's `%config` (Fedora, openSUSE), pacman's `backup=()` (Arch) --
  and every file no package owns (made on this machine: `fstab`, `hosts`,
  network connections, ...). A package's file there that it does not declare
  as configuration (data, links into `/usr`) is left out. Without a package
  database every text file in `/etc` counts.
- in home folders: everything in XDG's `~/.config` (and flatpak apps' config
  folders); elsewhere in the hidden places only names that leave no doubt
  (`*.conf`, `*.ini`, `*.cfg`, `config`), the user's start-menu entries and
  `~/.ssh/config`; at the top the dotfiles every Unix knows (`.bashrc`,
  `.profile`, `.gitconfig`, `.Xresources`, ...).
- Defaults, `/boot`, the cron spool: their fixed lists, as in both modes.

**All Likely Configuration Files (Broad Search)** -- finds more, and some
files that are not configuration: every text file in `/etc` and `~/.config`,
and everything in the home folder's hidden places whose name suggests
configuration (`*.json`, `*.xml`, `*.yaml`, `*rc`, ...), as described above.

In both modes the package manager's knowledge marks each file in `/etc`:
**bold** -- package configuration *changed* since it was installed, or a file
*made on this machine*; normal -- as installed; grey -- a package's file that
is not configuration (broad mode). The tooltip and the bar above the text say
which, and which package: "Configuration of adduser, as installed", "Set up by
grub-efi-amd64 at installation, changed since", "Made on this machine: no
package owns it". Changes are found by comparing with the checksum the
package manager recorded (MD5, or RPM's SHA-256).

**View → Only Customized System Files** (Ctrl+M) leaves only those bold files:
what was customized on this machine.

The dpkg backend is tested on Debian 13; the pacman and RPM parsers are
tested against their formats, not yet on a running Arch or Fedora.

Hidden files and folders are included. Folders appear only when they lead to
a configuration file; files are the leaves, folders first. Never shown:
binaries, files over 2 MB, history and log files, pictures, keys and
certificates, caches, browser storage, Wine's `drive_c`, Steam, flatpak
trees, version-control folders, Trash, the symlink farms in
`/etc/alternatives` and `/etc/rc?.d`. A file or folder this user cannot read
is listed with a lock, its owner in the tooltip. Symlinked folders are not
followed; symlinked files are (the tooltip shows the target). Scanning takes
well under a second.

The filter box narrows the tree by name; the address bar shows the open file
and goes wherever a path typed into it points (with completion), also outside
the tree. **Favorites** (Ctrl+D) keeps files at hand.

## The editor

- line numbers, the current line marked, the bracket matching the one at the
  cursor marked, indentation kept on Enter
- highlighting for config (key value, `#`), INI, systemd units, desktop
  entries and KDE config (`[Group][Sub]`, `Name[de]=`), shell, JSON, XML, YAML,
  TOML -- detected from name, folder and first lines, or chosen under
  View → Syntax; colours follow a light or dark theme
- **Find** (Ctrl+F, F3, Shift+F3): every match marked, "3 of 12", match case,
  whole words, regular expression; **Replace** (Ctrl+H), Replace All in one
  undo step, `\1` for groups
- **Find in All Files** (Ctrl+Shift+F): every readable file in the tree, the
  results grouped by file; a click opens the line
- Go to Line (Ctrl+G), Toggle Comment (Ctrl+/ with the format's comment
  character), word wrap, show whitespace, tab width, zoom (Ctrl+wheel)
- another program changing the file: reloaded when there are no unsaved
  edits, else asked

## Saving

- The encoding (UTF-8 with or without BOM, else Latin-1) and line endings (LF
  or CRLF) stay as they were.
- A symlink is saved through to its target; the link stays a link.
- The file is replaced atomically and keeps its permissions and -- saved as
  root -- its owner and group: a user's file edited as root stays theirs.
- Checked first: `sudoers` and `/etc/sudoers.d/*` with `visudo` -- an error is
  **refused**, as a broken sudoers locks everyone out of sudo; JSON and XML
  parsed; `/etc/fstab` with `findmnt --verify`; `sshd_config` with `sshd -t`
  (as root) -- a problem is shown and saving asks.
- New File creates an empty file (0644) in the selected folder, for a drop-in
  like `/etc/sysctl.d/99-local.conf`.

A file this user cannot write opens read-only with a bar naming its owner.
**Restart as root** reopens it as root at the same line -- with what was typed
so far (handed over in a private file under `/run/user/<uid>`, removed once
read).

## The icon

A block of blue cubes stepping down, two cubes floating off to the top right:
the classic registry-editor look -- an original drawing
(`icons/configedit.svg`), built into the program and installed to
`share/icons/hicolor/scalable/apps`.

## Layout

```
src/core/   ConfigScan (finding the files), PackageDb (dpkg/ucf, RPM, pacman),
            ConfigFile (load, save, checks)
src/ui/     MainWindow, CodeEditor, Highlighter, FindBar, RootRestart
icons/      configedit.svg
```
