# src: the game's code

All the C source files. Each one has a header with the same name in [`inc/`](../inc), except
`main.c`. The project's main [README](../README.md) explains how the parts work together.

| File | What it does |
|---|---|
| `main.c` | The main process. Starts the game in a second process with `fork()`, watches it, reaps it with `waitpid()`, and starts it again if it crashes or gets stuck |
| `thread_manager.c` | Starts the input thread and the game thread, watches them, and restarts the one that failed. Has their cancellation handlers |
| `watchdog.c` | Remembers when each thread and process last said "I am alive", in memory that both processes share |
| `button_queue.c` | Passes button presses from the input thread to the game thread, with a mutex and a condition variable |
| `game_engine.c` | The game's rules: the state machine, the color sequence and the animations. Also opens and closes the hardware |
| `input_manager.c` | Reads the buttons and removes the bouncing (libgpiod) |
| `led_manager.c` | Turns the LEDs on and off (libgpiod) |
| `sound_manager.c` | Plays tones on the buzzer (PWM, with c-periphery) |
| `logger.c` | Sends messages to syslog, gives each game its own log name, and deletes the oldest logs |
| `stats_manager.c` | Saves the scores and reaction times |

## Where to start reading
1. `main()` in `main.c`: the main process
2. `run_game()` in `game_engine.c`: the game process
3. `run_threads()` in `thread_manager.c`: the two threads
4. `run_state_machine()` in `game_engine.c`: the game itself

## Build
From the project's main folder, run `make`. The result is `bin/game_engine`. The main
[README](../README.md) shows how to set the compiler's path.
