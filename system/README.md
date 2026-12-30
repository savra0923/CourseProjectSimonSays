# system: scripts and settings for the Pi

These files make the game start with the Pi, write its logs, and start again if it fails. They are
not part of the C program.

| File | Where it goes on the Pi | What it does |
|---|---|---|
| `S99simon_says` | `/etc/init.d/` | Starts, stops and restarts the game |
| `S99monit` | `/etc/init.d/` | Starts, stops and restarts monit |
| `monitrc` | `/etc/monitrc` | Tells monit what to check |
| `simon_says.conf` | `/etc/rsyslog.d/` | Tells rsyslog to write each game's messages to its own file |

`make install` copies the two settings files, and the Buildroot package in the
[patch repository](https://github.com/savra0923/CourseProjectSimonSays_patch) copies the two scripts.

## Start scripts
BusyBox init runs the scripts in `/etc/init.d` in order when the Pi turns on. `S` means start, and
`99` means after the logs, the network and the time.

`S99simon_says` also:
- creates `/var/log/simon_says` as a link to `/root/simon_says/logs`, because `/var/log` is in RAM
- tells monit to stop watching before it stops the game. Otherwise monit would start it again
- waits until the game really ended, and kills it if it does not respond for 15 seconds

## monit
monit checks two things every 5 seconds:
1. The main process is running.
2. The main process updated `/var/run/game_engine.alive` in the last 20 seconds. If not, it is frozen.

If one of them fails, monit starts the game again. `monitrc` must have the permissions `600`, or
monit refuses to read it.

## rsyslog
The program only calls `syslog()`. Each game uses its own name, such as
`simon_says_2026-12-29_18-01-45`, and `simon_says.conf` uses that name for the log file. Messages
between games go to `/tmp/messages`.
