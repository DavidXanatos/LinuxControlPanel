# Control Panel

The LinuxCP tools in one window, as Windows' Control Panel (`control.exe`).

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/controlpanel           # the window
./Bin/linux-$(uname -m)/controlpanel services.msc   # starts that tool, as Windows' "control" does
```

## Views

**View by** (top right, or the View menu), remembered:

| View | What |
|---|---|
| Category | "Adjust your computer's settings": System and Security, Network and Internet, Hardware and Sound, User Accounts, Appearance and Personalization -- each with its tools as links; a category's page lists them with what they do and their Windows name, beside a pane with the other categories |
| Large icons / Small icons | All Control Panel Items, alphabetically |

**Folders** can group tools the views would otherwise list one by one, as
Windows groups its administrative tools under "Windows Tools": a folder in
`Lcp::folders()` (`Common/src/lcp/Components.cpp`) and its name in the
tools' `folder` field. It then shows in its category and the icon views, with
its tools inside. None is defined for now -- six of the seven tools are
administrative, so "Windows Tools" would only repeat the list.

Back, Forward and Up (Alt+Left/Right/Up) walk the places visited; the
address bar says where one is ("Control Panel > System and Security").

## Finding a tool

The search box (Ctrl+F) matches titles, descriptions, keywords and Windows
names -- "msc" finds every `.msc`, "cron" the Task Scheduler. Enter in it, or
in the address bar (View → Run, Ctrl+L), with a Windows name starts the tool
directly:

| Typed | Starts |
|---|---|
| `devmgmt.msc`, `hdwwiz` | Device Manager |
| `eventvwr.msc` | Event Viewer |
| `services.msc` | Services |
| `lusrmgr.msc`, `netplwiz` | Users and Groups |
| `taskschd.msc` | Task Scheduler |
| `ncpa.cpl` | Network Settings |
| `wf.msc`, `firewall.cpl`, `winbox` | Router and Firewall |
| `regedit`, `regedt32` | ConfigEdit |
| `desk.cpl` | Appearance (in the Control Panel) |

A tool is started from the Control Panel's own folder (the suite's `Bin/`),
else from the PATH; one that is not there is greyed.

## Appearance

**Appearance and Personalization → Appearance** (`desk.cpl`) is built into
the Control Panel, as an applet rather than a program of its own. It sets
the look of all the tools:

| Choice | What |
|---|---|
| Windows and buttons | **Native**, the desktop's own style (Breeze on KDE), or **Fusion**, Qt's own, the same on every desktop and distribution |
| Icons | **System icons**, the desktop's icon theme, or **LinuxCP icons**, the suite's own in the Windows look (`Common/icons`) |

Each choice applies to the Control Panel at once, with a preview of the
style's controls and of the icons, and to every tool the next time it
starts. It is kept in the desktop user's
`~/.config/LinuxControlPanel/Appearance.conf` -- also when the Control Panel
runs as root -- so root windows look as the user chose.

Applets are `Lcp::Component`s with an `applet` id and no program: the
Control Panel opens them in its window, and `controlpanel desk.cpl` opens it
there too.

## Start menu

**File → Add Tools to Start Menu** writes a desktop entry for the Control
Panel and each tool (and `controlpanel desk.cpl` for Appearance) into `~/.local/share/applications` (`linuxcp-*.desktop`,
pointing at the programs where they are, with the Windows names as keywords,
so the desktop's search finds `services.msc` too), and the ConfigEdit icon,
which no theme has, into `~/.local/share/icons`. The administrative tools go
under System, the Control Panel and Network Settings under Settings. **Remove
Tools from Start Menu** deletes exactly those (they are marked
`X-LinuxCP=true`). As root, the entries go to the desktop user and belong to
them.

**Restart as root** opens the Control Panel as root: the tools it starts are
root too.

## Layout

```
src/core/   Launcher (finding and starting tools, searching, the start menu)
src/ui/     MainWindow
```

The list of tools -- titles, Windows names, categories, icons, keywords -- is
`Common/src/lcp/Components.cpp`, shared with the suite.
