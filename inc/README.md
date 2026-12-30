# inc: the header files

Each header describes one module: its settings (`#define`), its types, and the functions that other
files may use. The code itself is in [`src/`](../src).

| File | What is in it |
|---|---|
| `simon_says.h` | What the whole project shares: the four colors, the game's times and the stop flag |
| `game_engine.h` | The states of the game, and `struct simon_game`, which holds everything the threads share |
| `thread_manager.h` | `struct child_thread`, and how long a thread gets to stop |
| `watchdog.h` | Who is watched, and after how long without a sign of life they count as stuck |
| `button_queue.h` | One button press, and the queue between the threads |
| `input_manager.h` | The buttons, and the clock function `current_time_ms()` |
| `led_manager.h` | The LEDs |
| `sound_manager.h` | The buzzer, and which PWM channel it uses |
| `logger.h` | `print_and_log()`, the logs' folder, and how many logs to keep |
| `stats_manager.h` | The statistics of one game and of all games, and where they are saved |

## Settings you may want to change

| Setting | File | Value | Meaning |
|---|---|---|---|
| `RESPONSE_TIMEOUT_MS` | `simon_says.h` | 5000 | Time to press a button. Must be shorter than `THREAD_TIMEOUT_MS` |
| `DEBOUNCE_MS` | `simon_says.h` | 20 | Time between the two checks of a button |
| `MAX_CLOCK_WAIT_SECONDS` | `simon_says.h` | 10 | How long to wait for NTP to set the clock |
| `THREAD_TIMEOUT_MS` | `watchdog.h` | 10000 | A thread that is silent for this long is stuck |
| `PROCESS_TIMEOUT_MS` | `watchdog.h` | 20000 | The same for the game process |
| `MAX_GAME_LOGS` | `logger.h` | 10 | How many game logs to keep |
| `MAX_SAVED_RUNS` | `stats_manager.h` | 15 | How many games to keep in `last_runs.txt` |

The GPIO pins are not here. They are at the top of `led_manager.c` and `input_manager.c`.
