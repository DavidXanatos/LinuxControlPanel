# Event Viewer

A Windows Event Viewer work-alike for Linux: the **systemd journal** -- the one
structured place where Linux keeps its logs today -- and the classic text files
under `/var/log`, in one window.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/eventviewer
```

## What it shows

| Tree node | What it is | journalctl equivalent |
|---|---|---|
| System Logs → All Events | everything | `journalctl` |
| System Logs → Errors and Warnings | priority warning and worse | `journalctl -p 0..4` |
| System Logs → System | the kernel and systemd (PID 1) | `_TRANSPORT=kernel + _PID=1` |
| System Logs → Kernel | kernel messages | `journalctl -k` (all boots) |
| System Logs → Security | the auth / authpriv facilities: sshd, sudo, polkit, login | `SYSLOG_FACILITY=4 SYSLOG_FACILITY=10` |
| Services → *unit* | one systemd unit | `journalctl -u unit` |
| Applications → *program* | one program name | `journalctl -t name` |
| Boots → *boot* | one boot, the current one first | `journalctl -b id` |
| Log Files → *file* | a text log in `/var/log` (the last 8 MiB) | `less` |
| Custom Views → *name* | a saved filter | |

The table lists the selected view **newest first**, a page of 1000 at a time:
scrolling to the end loads the next older page (`--reverse --after-cursor`).
**Follow** (`Ctrl+L`) adds new events at the top as they are written
(`--follow`), keeping your place if you scrolled down. The model is capped at
200 000 events.

**Levels** are syslog's eight priorities in Event Viewer's five names:

| Level | Priorities |
|---|---|
| Critical | 0 emerg, 1 alert, 2 crit |
| Error | 3 err |
| Warning | 4 warning |
| Information | 5 notice, 6 info |
| Verbose | 7 debug |

Below the table, **General** shows the message and what a person asks first
(level, time, source, process, command line, unit, user, transport, kernel
device, message id, code location, boot, computer), **Details** every field the
journal recorded -- marked *trusted* when journald set it itself (`_` prefix),
which the logging program cannot forge.

## Filtering

**Action → Filter Current Log…** (`Ctrl+Shift+F`), like Event Viewer's: levels,
source (program), unit, a time range, text, and the boot. Source and unit offer
what the journal holds; several values are comma-separated. The search box in
the toolbar filters by text as you type (a literal, case-insensitive
`--grep`). **Save Filter as Custom View** keeps the view and filter under a name
(in the settings); right-click a custom view to delete it. Right-click an event
for *Show Only Source / Unit / This Boot*.

A view's own levels and the filter's are intersected, not added: the filter
"Error" on *Errors and Warnings* shows errors only. (journalctl would OR two
`PRIORITY=` terms; `JournalQuery` computes the intersection itself.)

## Permissions

A user sees only their own events unless they are root or in the
`systemd-journal` (or `adm` / `wheel`) group. Event Viewer says so in a bar at
the top, with the group command and a **Restart as root** button (also under
File). It restarts through `pkexec` like Device Manager: the window closes only
once the root window is up, so a cancelled authentication leaves it open. Log
files only root can read are listed with a lock and say so when opened.

## Saving and copying

**File → Save Events As…** writes the loaded events of the view as text, CSV
(for spreadsheets) or JSON lines with every field. **Copy** (`Ctrl+C`) copies
the selected events as lines, **Copy Details** (`Ctrl+Shift+C`) every field of
the current one.

## How it reads the journal

Through `journalctl --output=json`, the tool every systemd distribution ships:
no libsystemd headers, so the suite's "Qt Widgets and Concurrent only" holds.
Pages and the tree's lists (boots, units, program names) are read on a worker
thread; `--follow` runs as a long-lived process. `JournalQuery` turns a view
plus filter into arguments, keeping journalctl's rules: terms on different
fields are ANDed, on the same field ORed, `+` separates alternatives -- every
filter term is added to each alternative of a view.

## Layout

```
src/core/   JournalEntry, JournalQuery, Journal (journalctl access and the
            follower), LogFiles -- no Qt Widgets dependency
src/model/  EventModel -- the table
src/ui/     MainWindow, DetailsPane, FilterDialog, RootRestart
```
