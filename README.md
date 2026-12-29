# Simon Says

A Simon Says memory game in C for the Raspberry Pi 5, running on a Buildroot Linux image.
Final project by Sapir Avrahami, Abra Bootcamp Q4 2026.

**To install the game, use the patch repository:**
https://github.com/savra0923/CourseProjectSimonSays_patch

## Contents
- [The project](#the-project)
- [Wiring](#wiring)
- [Install and run](#install-and-run)
- [How the code works](#how-the-code-works)
- [What happens when something fails](#what-happens-when-something-fails)
- [Changes from the original design](#changes-from-the-original-design)

## The project
The Pi shows a sequence of colors with four LEDs, each with its own tone. The player repeats it
with four buttons.

1. Press any button to start. The LEDs and the buzzer play a start animation.
2. Watch the sequence, then press the buttons in the same order.
3. After each successful round you hear two rising tones, and the sequence gets one color longer.
4. The game ends if you press a wrong button, or press nothing for 5 seconds.

The score is the number of rounds completed. The game also measures reaction times, and saves
the statistics and a separate log for each game.

## Wiring
The numbers are BCM GPIO numbers.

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

## Install and run
The game is a Buildroot package. The
[patch repository](https://github.com/savra0923/CourseProjectSimonSays_patch) adds it to Buildroot,
and explains how to build the image and write it to an SD card.

The game starts when the Pi turns on. To control it on the Pi:
```bash
/etc/init.d/S99simon_says start
/etc/init.d/S99simon_says stop
/etc/init.d/S99simon_says restart
monit status        # what monit sees
```

| Where on the Pi | What |
|---|---|
| `/usr/bin/game_engine` | The program |
| `/etc/monitrc` | What monit checks |
| `/etc/rsyslog.d/simon_says.conf` | Sends each game's messages to its own log file |
| `/var/log/simon_says/` | One log per game, the newest 10 |
| `/tmp/messages` | Messages between games, and restarts |
| `/root/simon_says/stats.txt` | Games played, high score, total score, fastest reaction |
| `/root/simon_says/last_runs.txt` | The last 15 games |

To compile only the game, without building an image:
```bash
make CC=/path/to/buildroot/output/host/bin/aarch64-linux-gcc SYSROOT=/path/to/buildroot/output/staging
```

## How the code works
There are two processes, and the game process has two child threads:
```
monit ──watches──> main process ──watches, reaps, restarts──> game process
                                                                ├─ input thread ──> button queue ──┐
                                                                └─ game thread (state machine) <───┘
```

- **The main process** does not play. It starts the game process with `fork()` and watches it.
- **The input thread** reads the buttons, removes the bouncing, and puts each press in a queue with
  the time it happened.
- **The game thread** takes presses from the queue and runs the game. It is the only one that
  changes the game's state.
- **The queue** is a circular buffer. A mutex protects it, and a condition variable lets the game
  thread sleep until there is a press.

The game thread is a state machine. Each state is one function that returns the next state:
```
IDLE → START_GAME → SHOW_SEQUENCE → WAIT_FOR_INPUT → CHECK_INPUT → GAME_OVER → IDLE
```
A correct press goes back to `WAIT_FOR_INPUT`, or to `SHOW_SEQUENCE` when the round is complete.
A timeout goes from `WAIT_FOR_INPUT` to `GAME_OVER`.

| File in `src/` | What it does |
|---|---|
| `main.c` | The main process: starts, watches and restarts the game process |
| `thread_manager.c` | The threads, their cancellation handlers and restarts |
| `watchdog.c` | Remembers when each thread and process last said "I am alive" |
| `game_engine.c` | The state machine and the game's rules |
| `button_queue.c` | Passes button presses between the threads |
| `input_manager.c`, `led_manager.c` | Buttons and LEDs, with libgpiod |
| `sound_manager.c` | The buzzer, with PWM through c-periphery |
| `logger.c` | Messages through `syslog()`, and deleting old logs |
| `stats_manager.c` | Scores and statistics |

The `system/` folder has the start scripts and the settings of rsyslog and monit.

**Logs:** the program only calls `syslog()`, and rsyslog writes the files. Each game uses its own
name, such as `simon_says_2026-12-29_18-01-45`, and rsyslog uses that name for the log file.

## What happens when something fails

| Problem | Who notices | What happens |
|---|---|---|
| A thread ends with an error, or gives no sign of life for 10 seconds | The game process | The thread is cancelled and started again |
| The game process crashes, or gives no sign of life for 20 seconds | The main process | It is reaped with `waitpid()` and started again |
| The main process is gone, or frozen for more than 20 seconds | monit | The whole program is started again |

When a thread is cancelled, its cancellation handler cleans up after it. For example, the game
thread's handler turns off the LEDs and the buzzer.

## Changes from the original design
The original plan is in the [proposal](Project_Proposal_Sapir_Avrahami.pdf) and the
[Preliminary Design Review](Preliminary_Design_Review.md) (PDR). This is what changed, and why:

| Original plan | What I did | Why |
|---|---|---|
| Detect presses with GPIO edge events | The input thread checks the buttons every 10 ms | Simpler, and fast enough for a person |
| Possible display and logger threads | Only the input and game threads | rsyslog already writes the logs in a separate process, and printing a short text does not need a thread |
| Limit the logs with rotation | One log per game, and the game deletes the oldest | It is easier to find a game by its date, and no extra program is needed |
| Start a game from the terminal | Press any button | The game starts with the Pi, so it needs no keyboard or screen |
| Do not start without a valid clock | Wait 10 seconds for NTP, then start anyway | The game can be played without a network. Until the clock is set, dates are wrong and sequences may repeat |
| An `ERROR` state that closes the program | The part that failed is started again | The game recovers without help |
| No plan for crashes or freezes | A watchdog for each thread and process, a separate game process, and monit | A program that starts with the device should keep working by itself |
| Separate `gpio_hw`, `timer_manager` and `display_manager` modules | Their work is inside the modules that use it | Each was only a few lines of code |
| Different GPIO pins for most parts, and the buzzer on GPIO 18 | The pins in [Wiring](#wiring) | They match the circuit I built |

### Why does the game use threads?
After starting the project, I noticed that the game doesn't really need threads: one thread could
check the buttons and run the game. I kept them to show that I know how to work with threads.
A version without them is in the
[`no_threads` branch](https://github.com/savra0923/CourseProjectSimonSays/tree/no_threads).
