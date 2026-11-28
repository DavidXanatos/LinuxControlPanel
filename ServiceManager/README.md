# Services

A Windows Services (`services.msc`) work-alike for systemd: every service of
the system -- or of your own session -- with its status and startup type, to
start, stop, restart, reload and set how it starts.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/servicemanager
```

## The list

| Column | What it is |
|---|---|
| Name | the unit without `.service`; the icon is its status |
| Description | the unit's `Description=` |
| Status | **Running**, **Active (exited)** (a one-shot that has done its work), **Stopped**, **Failed**, Starting… / Stopping… / Reloading… |
| Startup Type | Windows' names for the unit file state, below |
| State | systemd's own words: load state · sub state |

**Startup types**

| Startup Type | systemd | Meaning |
|---|---|---|
| Automatic | `enabled` | started at boot (`systemctl enable`) |
| Manual | `disabled` | started only by hand or when another unit needs it |
| Disabled | `masked` | cannot be started at all (`systemctl mask`) |
| Static | `static`, `indirect`, `generated`, `transient` | no startup setting of its own; runs when a unit, socket or timer needs it |

Listed: the loaded services in every state (`systemctl list-units --all`) and
the installed unit files that are not loaded (`list-unit-files`), merged by
name, so a disabled service nothing has needed yet is there too. Left out:
templates (`getty@.service` -- their instances are listed), aliases
(`sshd.service` is ssh.service's second name) and names other units mention for
software that is not installed (`not-found` without a unit file).

**Show** filters to Running, Stopped, Failed, Automatic or Disabled; the search
box matches name and description. The list refreshes every 10 seconds while
the window is active, in place -- the selection and scroll position stay.
**System services / My user services** switches to `systemctl --user` (not
offered when running as root, who has no session of its own).

## Changing a service

Start, Stop, Restart and Reload from the toolbar, the context menu, the
extended pane on the left (services.msc's "Extended" view) or the Properties
dialog. **Startup Type** sets Automatic (`enable`), Manual (`disable`) or
Disabled (`mask`); from Disabled, `unmask` runs first. Like Windows, setting a
startup type does not start or stop the service.

Changes go through `systemctl`, which asks polkit: for a system service the
desktop's password dialog appears, and the program itself stays unprivileged.
**File → Restart as root** runs Services as root instead (through `pkexec`, as
Device Manager and Event Viewer do), so changes need no password each.
Several steps (Disabled → Automatic is `unmask`, then `enable`) run in order;
the first failure stops the rest and shows systemctl's reason.

A service whose own unit file is in `/etc/systemd/system` (one an administrator
wrote) cannot be masked -- systemd would put the mask there; the message says
so and suggests Manual.

## Properties

Double-click, or `Alt+Return`:

- **General** -- service name, description, unit file, command, the user it
  runs as, type and restart policy, the startup type to change, and the status:
  main PID, since when, memory, CPU time, tasks, with Start / Stop / Restart /
  Reload.
- **Dependencies** -- Requires, Requisite, Bound to, Wants, Starts after /
  before, Conflicts with, Wanted by, Required by, Triggered by.
- **Log** -- the service's latest 300 journal lines.
- **Unit File** -- `systemctl cat`: the file and its drop-ins as systemd reads
  them.

**File → Export List…** writes the shown services as CSV.

## Layout

```
src/core/   Service, Systemctl (list, show, cat, journal; SystemctlJob for
            changes) -- no Qt Widgets dependency
src/model/  ServiceModel, ServiceFilterProxy
src/ui/     MainWindow, PropertiesDialog, RootRestart
```
