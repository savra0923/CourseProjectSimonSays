# Simon Says

A Simon Says memory game in C for the Raspberry Pi 5, running on a Buildroot Linux image.
Final project, Abra Bootcamp Q4 2026.

## How to play
1. Press any button to start. The LEDs and the buzzer play a start animation.
2. Watch the sequence of colors, then press the buttons in the same order.
3. After each successful round you hear two rising tones, and the sequence gets one color longer.
4. The game ends if you press a wrong button, or press nothing for 5 seconds.

Your score is the number of rounds you completed.

## Wiring
The numbers are BCM GPIO numbers. They replace the planned pins in the proposal and in the
preliminary design review.

| Color | LED | Button |
|---|---|---|
| Red | GPIO 10 | GPIO 21 |
| Green | GPIO 22 | GPIO 20 |
| Blue | GPIO 27 | GPIO 16 |
| Yellow | GPIO 17 | GPIO 19 |

- **LEDs:** GPIO → 220-330 Ω resistor → LED → GND.
- **Buttons:** GPIO → 1 kΩ resistor → button → GND. The code turns on the internal pull-up
  resistors, so a pressed button reads 0.
- **Passive buzzer:** GPIO 12 (hardware PWM), through a 1 kΩ resistor and a 2N2222 transistor.

## Build the image
The game is a Buildroot package. The patch that adds it to the course's Buildroot, and the
instructions, are in a separate repository:
https://github.com/savra0923/CourseProjectSimonSays_patch

### Build only the game
```bash
make CC=/path/to/buildroot/output/host/bin/aarch64-linux-gcc SYSROOT=/path/to/buildroot/output/staging
```
The result is `bin/game_engine`.

## Run it
The game starts when the Pi turns on. To control it:
```bash
/etc/init.d/S99simon_says start
/etc/init.d/S99simon_says stop
/etc/init.d/S99simon_says restart
```

`stop` also tells monit to leave the game alone, so monit does not start it again. To see what
monit sees, run `monit status`.

| Where on the Pi | What |
|---|---|
| `/usr/bin/game_engine` | The program |
| `/etc/monitrc` | What monit checks |
| `/etc/rsyslog.d/simon_says.conf` | Sends each game's messages to its own log file |
| `/var/log/simon_says/` | One log per game, the newest 10. A link to `/root/simon_says/logs`, because `/var/log` is in RAM |
| `/tmp/messages` | Messages between games, and restarts |
| `/root/simon_says/stats.txt` | Games played, high score, total score, fastest reaction |
| `/root/simon_says/last_runs.txt` | The last 15 games |

## How it works
```
monit ──watches──> main process ──watches, reaps, restarts──> game process
                                                                ├─ input thread ──> button queue ──┐
                                                                └─ game thread (state machine) <───┘
```

The game thread runs a state machine:
```
IDLE → START_GAME → SHOW_SEQUENCE → WAIT_FOR_INPUT → CHECK_INPUT → GAME_OVER → IDLE
```
A correct press goes back to `WAIT_FOR_INPUT`, or to `SHOW_SEQUENCE` when the round is complete.
A timeout goes from `WAIT_FOR_INPUT` to `GAME_OVER`.

**If something fails:**
- A thread that ends with an error, or gives no sign of life for 10 seconds, is cancelled and
  started again.
- A game process that crashes, or gives no sign of life for 20 seconds, is reaped with
  `waitpid()` and started again.
- The main process is watched by **monit**. It starts the game again if the main process is gone,
  or if it did not update `/var/run/game_engine.alive` for 20 seconds.

| File | What it does |
|---|---|
| `main.c` | Main process: starts, watches and restarts the game process |
| `thread_manager.c` | The threads, their cancellation handlers and restarts |
| `watchdog.c` | Remembers when each thread and process last said "I am alive" |
| `game_engine.c` | The state machine and the game's rules |
| `button_queue.c` | Passes button presses between the threads (mutex and condition variable) |
| `input_manager.c`, `led_manager.c`, `sound_manager.c` | Buttons, LEDs and buzzer |
| `logger.c` | Messages through `syslog()`, and deleting old logs |
| `stats_manager.c` | Scores and statistics |

## Why does the game use threads?
After starting the project, I noticed that the game doesn't really need threads: one
thread could check the buttons and run the game. I kept them to show that I know how to
work with threads. A version without them is in the `no_threads` branch.

## What is different from the proposal
- **Buttons** are checked every 10 ms instead of using GPIO edge events. This is simple, and fast
  enough for a person.
- **Old logs** are deleted by the game instead of `logrotate`, because each game has its own file.
- **There is no logger or display thread.** rsyslog already writes the logs in a separate process.
