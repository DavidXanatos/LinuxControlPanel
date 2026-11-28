# Users and Groups

A Windows Local Users and Groups (`lusrmgr.msc`) work-alike: the local
accounts and groups, to create, change and delete.

```sh
./build.sh                                 # from the suite root
./Bin/linux-$(uname -m)/usermanager
```

## Reading

Users and groups come from `getent passwd` / `getent group`, so NSS sources are
included. **Groups** are all listed -- `sudo`, `audio`, `video` and the other
system groups are what one manages. **Users** lists the people and root (the
machine's administrator, as Windows lists its own); **Service accounts** adds
the accounts daemons run as (`www-data`, `messagebus`, ... -- outside
`UID_MIN`..`UID_MAX` of `/etc/login.defs`, root excepted), greyed.

| Users column | From |
|---|---|
| Name, Full Name, UID, Primary Group, Home, Shell | passwd (the full name is the first GECOS part) |
| Member Of | the group file's member lists |
| Status | `/etc/shadow`, root only: Active, Locked, No password, Password expired, Account expired, No login shell |
| Last Login | `last` (wtmp), "logged in now" when it says so |

The password state, its rules and the account expiry live in `/etc/shadow`,
which only root can read: as a user the list is read-only, with a bar offering
**Restart as root** (through `pkexec`, as in the other components).

## Changing (as root)

Everything goes through the system's own tools, so its rules apply
(login.defs, `/etc/skel`, the adduser hooks):

| Action | Tool |
|---|---|
| New User | `useradd` (home from skel, own user group or a chosen primary group, supplementary groups, expiry), then `chpasswd` and `chage --lastday 0` for "must change at next login" |
| Properties | one `usermod` with everything that changed (full name, room, phones, other; shell; home with or without moving it; UID; primary group; the complete group list; lock; expiry; rename with `--login`), then `chage` for the password rules under the account's new name |
| Set Password | `chpasswd` |
| Lock / Unlock | `usermod --lock` / `--unlock` |
| Delete | `userdel`, optionally `--remove` (home and mail spool) |
| New Group / Properties | `groupadd`, `groupmod` (rename, GID), `gpasswd --members` (the complete list) |
| Delete Group | `groupdel` |

A password is only ever written to `chpasswd`'s standard input -- never into a
command line other processes could read. GECOS parts lose any `:` or `,` (they
would split the field).

**Safeguards:** root cannot be deleted; the account behind this program (the
user who elevated it) can be neither deleted nor locked; removing it from
`sudo` or `wheel` asks first; a group that is someone's primary group cannot be
deleted. New users get Debian's usual desktop groups ticked (users, audio,
video, plugdev, netdev, cdrom, bluetooth, scanner, lpadmin).

## Layout

```
src/core/   Accounts (reading), AccountTool (the commands, CommandRunner)
src/model/  UserModel, GroupModel, AccountFilterProxy
src/ui/     MainWindow, UserDialog, GroupDialog + PasswordDialog, RootRestart
```
