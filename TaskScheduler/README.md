# Task Scheduler

A Windows Task Scheduler work-alike for everything Linux runs on a schedule:
systemd timers, cron, the periodic scripts and anacron -- in one library.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/taskscheduler
```

## The library

| Node | What | Can be |
|---|---|---|
| systemd Timers → System | `systemctl list-timers --all` + the unit files not loaded | run, enabled/disabled (polkit asks); edited and deleted when created here (root) |
| systemd Timers → Mine | `systemctl --user` timers | everything |
| Cron → My crontab (root's, as root) | `crontab -l` | everything |
| Cron → System | `/etc/crontab`, `/etc/cron.d/*` | everything, as root |
| Cron → Other users (root) | `crontab -u <user> -l` | everything; Run runs it as that user (`runuser`) |
| Periodic Scripts → cron.hourly/daily/weekly/monthly | the files run-parts runs | run, enabled/disabled (the executable bit), as root |
| anacron | `/etc/anacrontab` | run, as root |

Columns: Name, Status (Ready / Running / Disabled), Triggers (in words), Next
Run Time, Last Run Time, Last Run Result, Action, Runs As. Below: General,
Triggers (the next five runs), Action, and History -- the timer's service
journal, or cron's log lines for the command (root, or the systemd-journal
group, can read those). The list refreshes every 30 seconds.

## Creating and editing

**Create Task** (`Ctrl+N`): name, description, a **cron job** or a **systemd
timer**, for me or -- as root -- for the system (with Run as), the trigger and
the command.

The trigger is a preset -- every N minutes, hourly at a minute, daily at a
time, weekly on chosen days, monthly on a day, at boot -- or an expression of
your own. Either way the dialog shows it in words and the next five runs:
computed here for cron, by `systemd-analyze calendar` for timers. An invalid
schedule cannot be saved.

| | Cron job | systemd timer |
|---|---|---|
| Mine | a line in my crontab (`crontab -`) | `~/.config/systemd/user/lcp-<name>.{service,timer}` |
| System (root) | a line in `/etc/cron.d/linuxcp-tasks`, never in `/etc/crontab` or a package's file; the file goes when its last task does | `/etc/systemd/system/lcp-<name>.{service,timer}` |
| Missed runs | not caught up | `Persistent=true` when ticked |
| Logged | cron's log | the service's journal, with its exit status |

A crontab is changed line by line: comments, variables and other entries stay
as they were. A task's name sits in a comment above its line
(`#lcp-task: name | description`); **Disable** comments the line out with a
marker (`#lcp-disabled# `), **Enable** restores it. A crontab left empty is
removed (`crontab -r`), not kept empty.

A timer created here carries `X-LinuxCP-Task=` (systemd ignores it); only those
are edited or deleted. A package's timer or script is never rewritten -- it is
switched on or off (`systemctl edit` changes a timer for good). The command
becomes `ExecStart=/bin/sh -c "..."` with `\`, `"`, `%` and `$` escaped, so
the shell sees exactly what was typed, and it reads back unchanged.

## Cron schedules

`CronSchedule` reads what cron(8) reads -- five fields with `*`, values,
ranges, steps, lists and month/day names, `7` as Sunday, and `@yearly`,
`@monthly`, `@weekly`, `@daily`, `@hourly`, `@reboot` -- with cron's rule that
two restricted day fields match when either does. It describes a schedule
("At 09:00 on weekdays", "Every 15 minutes") and computes the next runs
(a date that never comes, like 31 February, is reported as such).

## Layout

```
src/core/   CronSchedule, CronTable (+ CronFiles), Timers, Tasks (the library
            and its operations) -- no Qt Widgets dependency
src/model/  TaskModel, TaskFilterProxy
src/ui/     MainWindow, TaskDialog, RootRestart
```
