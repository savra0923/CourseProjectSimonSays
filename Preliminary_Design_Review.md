# Preliminary Design Review (PDR)

## Electronic Memory and Reaction Game on Raspberry Pi

**Project team:** Sapir Avrahami  
**Document status:** Draft for review  
**Version:** 0.1  
**Date:** December 2026  
**Platform:** Raspberry Pi with Buildroot Linux; Embedded C

> This is a preliminary design baseline prepared from the project proposal and the System Analysis 1 PDR workshop. Items marked **TBD** or **assumption** need confirmation before detailed design. The PDR defines the proposed structure and interfaces; it is not yet a final schematic or implementation specification.

## 1. Purpose and review objectives

This PDR describes how the proposed electronic memory game will be structured to satisfy its expected capabilities and constraints. It supports review of architectural feasibility, component choices, interfaces, development stages, and verification approach before detailed implementation and hardware layout.

The review seeks agreement on the allocated design baseline: the subsystem decomposition, major hardware selections, software responsibilities, interfaces, preliminary resource and quality targets, and the open actions listed at the end. Approval should authorize detailed design and implementation planning.

## 2. Project functional description

The system is a single-player, Simon-style memory and reaction game. At startup it initializes the hardware and presents instructions. A round displays the current color sequence using four LEDs and corresponding tones. The player repeats the sequence using four matching buttons. A correct round adds one randomly selected color to the sequence and advances the level. An incorrect button or expiration of the response deadline ends the game. The application reports the result and records game statistics.

The initial prototype will run the game logic as a single-threaded application to validate behavior. The intended integrated design then separates GPIO event capture and game processing with a thread-safe event queue. Threads for display and logging are planned where they provide useful separation and do not compromise timing.

### 2.1 Operational concept

1. The player starts a game from the terminal (exact command or start control: **TBD**).
2. Before a game starts, the system obtains a valid wall-clock time from a battery-backed RTC or network time synchronization (NTP), then seeds the C pseudo-random number generator (PRNG) from that time. It generates the color sequence from the PRNG.
3. The system illuminates each sequence color in order and plays its associated tone.
4. The system accepts the player's button presses, timestamps them, and gives button feedback.
5. The game engine validates each press and measures response time against a configured deadline.
6. On a correct sequence, the engine advances the level and appends a color. On an error or timeout, it ends the game.
7. The display shows status, level, score, and final result. The logger stores a game summary and relevant events.

### 2.2 Preliminary functional requirements

These IDs establish traceability for the design draft. Thresholds not stated in the proposal remain TBD and must be agreed before verification.

| ID | Requirement | Planned verification |
|---|---|---|
| FR-01 | The system shall provide four distinguishable color indicators using red, green, blue, and yellow LEDs. | Demonstration / inspection |
| FR-02 | The system shall accept player input from four corresponding push buttons. | Test |
| FR-03 | The system shall generate and present an ordered sequence of color indications and associated tones. | Demonstration / test |
| FR-04 | The system shall compare player inputs with the displayed sequence in order. | Test with correct and incorrect sequences |
| FR-05 | After a successful round, the system shall extend the sequence by one randomly selected color and advance the game level. | Test over multiple rounds |
| FR-06 | The system shall end the active game after an incorrect input or an input deadline expiration. | Test both termination cases |
| FR-07 | The system shall measure and report player reaction time. Definition of start/end events and summary statistic: **TBD**. | Instrumented test |
| FR-08 | The system shall present game instructions, current status, level/score, and the final result in a terminal display. | Demonstration |
| FR-09 | The system shall record game date/time, completed level, final score, reaction-time statistics, result, and relevant errors. | Inspection / test of log output |
| FR-10 | The system shall detect button events using GPIO edge events and apply software debouncing. | Test / inspection |
| FR-11 | The application shall initialize and release hardware and synchronization resources cleanly, including on an error path. | Inspection / fault-injection test |
| FR-12 | Before starting a game, the application shall ensure that system wall-clock time is valid and use it to seed the C PRNG used for sequence generation. | Test with valid RTC/NTP time and with unavailable time sources |

## 3. Non-functional requirements and constraints

| ID | Quality / constraint | Preliminary design target or constraint | Verification approach |
|---|---|---|---|
| NFR-01 | Timing | LED step duration, inter-step gap, response deadline, and debounce interval are configurable; numeric values **TBD**. Timing measurements use `CLOCK_MONOTONIC`. | Instrumented timing tests |
| NFR-02 | Responsiveness | Button events are timestamped at capture and processed without loss during an active input window. Maximum latency/loss threshold **TBD**. | Stress test and event timestamp analysis |
| NFR-03 | Reliability | No game-state corruption from concurrent input, display, or logging activity. The game thread is the sole owner of game state and LED control. | Concurrency tests / inspection |
| NFR-04 | Electrical safety | Raspberry Pi GPIO uses 3.3 V logic and is not 5 V tolerant. LED current limiting and a suitable buzzer driver are required. | Schematic and wiring inspection; component datasheet review |
| NFR-05 | Portability | Hardware access is isolated behind a GPIO abstraction. GPIO and PWM backend compatibility with the selected Pi model and Buildroot image must be confirmed. | Build and integration on target |
| NFR-06 | Maintainability | Game logic, input, timing, sound, display, and logging are separated into modules with documented interfaces. | Design/code inspection |
| NFR-07 | Resource use | CPU, RAM, storage, and power budgets are **TBD** after target selection and profiling. | Measure on target |
| NFR-08 | Log management | Log growth is bounded through configured rotation/retention, if a system logging service is included in the image. | Configuration inspection and rotation test |
| NFR-09 | Startup time validity | The application shall not start a game until a valid wall-clock time is available from the configured battery-backed RTC or NTP source. The system shall report a clear startup error if neither source provides valid time. | Startup tests with RTC, NTP, and unavailable sources |
| CON-01 | Platform | Raspberry Pi single-board computer running Buildroot Linux; exact board revision and image configuration **TBD**. | Configuration inspection |
| CON-02 | Language/toolchain | Embedded C, GCC, Make, and POSIX threads. | Build inspection |
| CON-03 | Hardware interface | Four GPIO LED outputs, four GPIO button inputs, and PWM-capable buzzer output are planned. Pin allocation is provisional. | Pin map and target inspection |
| CON-04 | Assembly | Breadboard and jumper wires; no custom PCB in project scope. | Inspection |
| CON-05 | Time source | The Raspberry Pi may not retain accurate wall-clock time while powered off unless the selected configuration includes a battery-backed RTC. Network time requires network access and a configured time synchronization service. | Platform configuration and startup test |

## 4. System architecture

### 4.1 Project block diagram

```mermaid
flowchart TB
  Player[Player]
  subgraph RPi["Raspberry Pi / Buildroot Linux"]
    App[Main C application]
    Game[Game Engine / FSM]
    Input[Input Manager]
    Queue[Thread-safe Event Queue]
    Timer[Timer Manager]
    LED[GPIO / LED Control]
    Sound[Sound Manager / PWM]
    Display[Display Manager / Terminal]
    Logger[Logger / syslog API]
    App --> Game
    Input --> Queue --> Game
    Game --> Timer
    Game --> LED
    Game --> Sound
    Game --> Display
    Game --> Logger
  end
  Player -->|button presses| Buttons[4 push buttons]
  Buttons -->|GPIO edge events| Input
  LED -->|GPIO outputs| LEDs[4 LEDs]
  Sound -->|PWM| Driver[Transistor driver]
  Driver --> Buzzer[Passive piezo buzzer]
  Display -->|text| Player
  Logger -->|game/event records| Log[System log / file]
```

### 4.2 Hardware platform and interface allocation

The Raspberry Pi executes the C application on Buildroot Linux. Components are assembled on a breadboard and connect through the 40-pin header. Proposed BCM GPIO assignments below are carried forward from the proposal and must be checked against the selected board, enabled peripherals, and actual wiring before use.

| Signal | BCM GPIO | Direction / interface | Preliminary connection |
|---|---:|---|---|
| Red LED | 17 | Output | GPIO to LED through 220–330 Ω current-limiting resistor |
| Green LED | 27 | Output | GPIO to LED through 220–330 Ω current-limiting resistor |
| Blue LED | 22 | Output | GPIO to LED through 220–330 Ω current-limiting resistor |
| Yellow LED | 23 | Output | GPIO to LED through 220–330 Ω current-limiting resistor |
| Red button | 5 | Input / edge event | Button input with defined pull-up/down and debounce |
| Green button | 6 | Input / edge event | Button input with defined pull-up/down and debounce |
| Blue button | 13 | Input / edge event | Button input with defined pull-up/down and debounce |
| Yellow button | 19 | Input / edge event | Button input with defined pull-up/down and debounce |
| Passive buzzer | 18 (planned) | PWM output | PWM-capable pin to buzzer driver stage; confirm backend support |

All grounds must share a reference. Button wiring, pull-up/pull-down arrangement, and resistor placement require a reviewed schematic. The proposal mentions a 1 kΩ resistor for buttons and buzzer; exact circuit role and values are **TBD** and must be checked against the button topology, buzzer specifications, transistor drive needs, and Pi electrical limits. Do not connect a 5 V signal to a GPIO. The transistor driver is intended to keep buzzer load current off the GPIO; its base resistor and pinout must be validated against the selected transistor and buzzer.

### 4.3 Hardware block diagram

```mermaid
flowchart LR
  subgraph Pi["Raspberry Pi header (3.3 V GPIO)"]
    G17[GPIO 17]
    G27[GPIO 27]
    G22[GPIO 22]
    G23[GPIO 23]
    G5[GPIO 5]
    G6[GPIO 6]
    G13[GPIO 13]
    G19[GPIO 19]
    G18[GPIO 18 / PWM]
    GND[GND]
  end
  G17 --> R1[220–330 Ω] --> LED1[Red LED]
  G27 --> R2[220–330 Ω] --> LED2[Green LED]
  G22 --> R3[220–330 Ω] --> LED3[Blue LED]
  G23 --> R4[220–330 Ω] --> LED4[Yellow LED]
  B1[Red button] --> G5
  B2[Green button] --> G6
  B3[Blue button] --> G13
  B4[Yellow button] --> G19
  G18 --> Driver[2N2222 driver; resistor values TBD] --> Piezo[Passive buzzer]
  GND --- B1
  GND --- B2
  GND --- B3
  GND --- B4
  GND --- Driver
```

Diagram is conceptual and does not replace a wiring schematic. Polarity, pull resistors, transistor terminals, and buzzer connection details are pending detailed design.

### 4.4 Preliminary bill of materials

| Item | Quantity | Purpose / selection status |
|---|---:|---|
| Raspberry Pi board | 1 | Processing platform; exact model **TBD** |
| Red, green, blue, yellow LEDs | 1 each | Sequence indicators |
| 220–330 Ω, ¼ W resistors | 4 | LED current limiting; final value depends on LED forward voltage/current |
| Push buttons | 4 | Player input |
| 1 kΩ, ¼ W resistors | 5 proposed | Button/buzzer circuits per proposal; exact use and values **TBD** after schematic review |
| Passive piezo buzzer | 1 | Audio feedback; electrical specification **TBD** |
| 2N2222 NPN transistor | 1 | Buzzer driver; verify package pinout and ratings |
| Breadboard | 1 | Prototype assembly |
| Jumper wires | As needed | Interconnects |

The proposal includes product references for several components in `Project_Proposal_Sapir_Avrahami.pdf`. Verify exact parts and availability before purchase. No cost baseline is provided; obtain prices and establish a project budget (**TBD**).

## 5. Software architecture

### 5.1 Module decomposition

| Software unit | Responsibility | Main interface / data exchanged |
|---|---|---|
| `gpio_hw` | Initialize GPIO, configure lines, set LEDs, obtain button edge events, release resources | GPIO line handles; button line ID and monotonic timestamp; LED set/clear calls |
| `input_manager` | Debounce events, identify button, timestamp and enqueue accepted input | `ButtonEvent {button_id, timestamp_ns}` |
| `event_queue` | Bounded circular buffer protected by mutex and condition variable | Push/pop operations; queue-full and shutdown behavior **TBD** |
| `game_engine` | Sole owner of FSM, sequence, level, score, result, and LED sequencing | Processes button, timeout, and control events; invokes services |
| `timer_manager` | Monotonic deadline and elapsed-time operations | Deadline creation/check, timestamps, reaction-time calculations |
| `sound_manager` | Produce color and status tones using PWM-supported backend | Tone/frequency and duration request; exact frequencies **TBD** |
| `display_manager` | Render instructions, state, score, level, and outcome to terminal | Display event or snapshot; synchronization policy **TBD** |
| `logger` | Record game summaries, events, and application errors | Structured log fields; syslog API and service configuration |
| `main` | Parse configuration, initialize modules, start/stop threads, coordinate shutdown | Configuration and lifecycle control |

GPIO access is planned through libgpiod. PWM will use a Linux-supported interface available on the selected board/image. The interface and permissions must be proven on the actual Buildroot configuration before the hardware design is frozen.

### 5.2 FSM and concept of execution

```mermaid
stateDiagram-v2
  [*] --> INIT
  INIT --> IDLE: hardware ready
  INIT --> ERROR: initialization failure
  IDLE --> SHOW_SEQUENCE: start game
  SHOW_SEQUENCE --> WAIT_FOR_INPUT: sequence shown
  WAIT_FOR_INPUT --> CHECK_INPUT: button event
  WAIT_FOR_INPUT --> GAME_OVER: deadline expired
  CHECK_INPUT --> WAIT_FOR_INPUT: correct and more input expected
  CHECK_INPUT --> SHOW_SEQUENCE: sequence complete and correct / advance level
  CHECK_INPUT --> GAME_OVER: incorrect button
  GAME_OVER --> IDLE: result displayed and logged
  ERROR --> [*]: safe shutdown
```

The final-state transition details, including whether a start button or terminal command is used and whether the sequence display pauses between colors, are **TBD**. Only the game thread changes game state and controls LEDs. The input thread captures GPIO events and posts them to the queue. Timer expiration is delivered to the game engine as an event or checked against a monotonic deadline. Display and logging work must not block time-critical input processing.

### 5.3 Threading and synchronization

The proposal's planned threads are:

| Thread | Planned responsibility | Shared-state rule |
|---|---|---|
| Input thread | Wait for GPIO edge events, debounce, timestamp, enqueue | Does not modify game state |
| Game thread | Run FSM; control LEDs; coordinate timers and tones | Sole owner of game state |
| Display thread (planned) | Update terminal presentation | Receives snapshots/messages; does not read mutable state unsafely |
| Logger thread (planned) | Persist queued records | Receives immutable records |

The event queue is a mutex-protected circular buffer with a condition variable. Queue capacity, overflow behavior, event ordering, shutdown signaling, and thread priorities are **TBD**. The initial single-threaded prototype is retained as a development stage, not as the intended final architecture. Sound playback is initially called by the game thread; measure its impact before deciding whether to introduce a separate sound thread and queue.

### 5.4 Interface and data definitions (preliminary)

* `ButtonId`: `RED`, `GREEN`, `BLUE`, `YELLOW`.
* `ButtonEvent`: button identifier and monotonic capture timestamp.
* `GameEvent`: button event, timeout, start request, shutdown, or hardware error.
* `GameResult`: timestamp, completed level, score, result reason, reaction-time summary.
* Time values: monotonic nanoseconds internally; human-readable date/time for logs.

The C header/API signatures, queue capacity, score definition, random seed policy, event overflow handling, and log format will be completed in detailed design and reviewed at CDR.

### 5.5 Random sequence generation and system time

The game will use a C pseudo-random number generator to select each new color. The PRNG will be seeded once during application startup, after the system has a valid wall-clock time. The proposed seed source is the current system time (for example, seconds from `time()`); the sequence-selection function will map PRNG output into the four valid color identifiers. The exact PRNG API and mapping will be selected in detailed design, with care to avoid biased range mapping where practical. `CLOCK_MONOTONIC` remains the source for elapsed-time measurement and reaction-time deadlines; it is not a substitute for calendar time and is not used as the time-of-day seed.

The Pi's system clock may not know the correct date/time after a full power disconnect unless the target has a battery-backed real-time clock (RTC). The proposed startup flow is therefore: initialize the time source, wait for the RTC to provide valid time or for the configured NTP client to synchronize, then seed the PRNG and allow the player to start. If neither source is available within a configured startup timeout (**TBD**), the application will show a clear error and will not start a game. The project must choose and configure one of these approaches (or support both): add a compatible battery-backed RTC, or enable network access and NTP time synchronization in the Buildroot system. NTP requires a network connection and a time-sync service included in the image; it cannot be assumed available in offline operation.

For tests, the PRNG should support a fixed seed so sequence behavior can be repeated. Production startup uses the validated wall-clock seed. This is a gameplay sequence generator, not a cryptographic random number generator.

## 6. Development plan

| Stage | Work and outputs | Exit evidence |
|---|---|---|
| 1. Confirm design inputs | Select Pi model and Buildroot image; confirm GPIO/PWM support; settle game rules, timing thresholds, wiring, and log format | Approved decisions/open items resolved; pin map and interface notes |
| 2. Logic prototype | Implement single-threaded FSM, sequence generation, input simulation, timeout and scoring behavior | Unit tests for state transitions and sequence validation |
| 3. Hardware bring-up | Build reviewed breadboard circuit; verify safe GPIO, LEDs, buttons, PWM and buzzer independently | Bring-up checklist and measured signals/observations |
| 4. Modular integration | Add GPIO abstraction, input manager, timer, sound, display and logger modules | Module-level verification and integration record |
| 5. Concurrent architecture | Add input and game threads plus synchronized event queue; add display/logger threads if justified | Concurrency, queue, and latency verification |
| 6. System verification | Run functional, timing, fault, and endurance scenarios on target | Requirements verification matrix and defect disposition |
| 7. Review and handoff | Update design documents and user instructions; close PDR actions and conduct final design review | Reviewed baseline and implementation/test artifacts |

Schedule dates and effort estimates are **TBD**. The staged plan reflects the proposal's decision to validate game logic before adding multithreading.

## 7. Quality assurance and verification approach

Verification will use inspection, analysis, demonstration, and test, selecting the method that gives observable evidence for each requirement. Detailed pass/fail thresholds must be set before formal test execution.

| Verification area | Example method and evidence |
|---|---|
| Game behavior | Unit tests for valid/invalid inputs, sequence growth, level/score, timeout, and FSM transitions; test report linked to FR IDs |
| GPIO and hardware | Inspect schematic and wiring; demonstrate each LED, button, and tone; confirm no signal exceeds GPIO electrical limits |
| Input quality | Exercise bounce and rapid press patterns; verify debounce and one accepted event per physical press under defined conditions |
| Timing and reaction measurement | Compare monotonic timestamps and deadlines to a reference measurement; report measured error against TBD tolerance |
| Event queue/concurrency | Exercise empty/full queue, wakeup, ordering, shutdown, and concurrent producer/consumer operation; use stress tests and code inspection |
| Logging | Verify required fields, correct result cases, error records, persistence, and configured rotation/retention |
| Resource behavior | Measure CPU, RAM, storage growth, and responsiveness on target; compare with budgets to be established |
| Recovery | Inject initialization and runtime errors; verify safe outputs, resource release, clear error reporting, and orderly shutdown |

Each requirement will be assigned a verification method and linked to a test or inspection record. Maintain a requirements traceability matrix as the IDs and thresholds mature. Proposed review gates are: requirements and interface review before implementation; PDR allocation approval before detailed design; code/module review and integration checks during implementation; system verification before final demonstration.

## 8. Preliminary risks and mitigations

| Risk | Impact | Mitigation / evidence needed |
|---|---|---|
| GPIO/PWM Linux interfaces differ by Pi model or Buildroot configuration | Audio or GPIO integration may fail late | Select target early; prototype libgpiod and PWM access on the exact image; document enabled kernel support |
| Incorrect button or transistor circuit assumptions | Unreliable input or hardware damage | Produce and review a schematic; validate datasheets, pinout, pull network, and current before energizing |
| Button bounce or missed/duplicate events | Incorrect game outcomes | Debounce and timestamp edge events; verify with repeatable press tests |
| Blocking sound/display/logging delays input processing | Late or lost responses | Measure first; keep time-critical input capture separate; use queued background work where required |
| Thread synchronization and queue policy remain undefined | Deadlock, data race, or dropped event | Specify queue capacity, overflow, shutdown, ownership, and test cases in detailed design |
| Response-time rules and score semantics are unspecified | Inconsistent gameplay and unverifiable behavior | Agree thresholds and definitions during Stage 1; record as configuration and requirement values |
| Logging service may not be included/configured in the image | Results unavailable or logs grow without bounds | Confirm syslog implementation and rotation in Buildroot; test persistence and retention |
| Clock is invalid after power loss and network time is unavailable | PRNG may receive a stale/default seed, causing repeated sequences; timestamps in logs may also be wrong | Select a battery-backed RTC or configure NTP; gate game start on valid time and show an error when unavailable |

## 9. Open items and PDR action list

| Action | Needed decision / deliverable | Owner | Status |
|---|---|---|---|
| PDR-A01 | Confirm exact Raspberry Pi model, board revision, and Buildroot configuration | Project team | Open |
| PDR-A02 | Confirm GPIO and PWM Linux interfaces, permissions, and available kernel drivers on target | Software/hardware | Open |
| PDR-A03 | Produce reviewed wiring schematic; resolve button pull network, resistor use, buzzer driver values, and transistor pinout | Hardware | Open |
| PDR-A04 | Define start interaction, round timing, response deadline, debounce interval, sequence length limit, score, and reaction-time calculation | Project team | Open |
| PDR-A05 | Define event queue capacity, overflow behavior, shutdown semantics, and whether display/logger require dedicated threads | Software | Open |
| PDR-A06 | Define resource budgets and performance acceptance thresholds | Project team | Open |
| PDR-A07 | Confirm logging backend, record format, storage location, rotation, and retention | Software/platform | Open |
| PDR-A08 | Establish cost and schedule baselines; verify component availability | Project team | Open |
| PDR-A09 | Choose a battery-backed RTC or NTP as the required valid-time source; confirm hardware/service, Buildroot configuration, and startup timeout/failure behavior | Project team / platform | Open |

## 10. Proposed PDR outcome

Subject to closure or explicit acceptance of the open actions, the project can proceed to detailed design using the architecture in this document as its allocated baseline: Raspberry Pi/Buildroot platform; four LED and four button GPIO channels; PWM buzzer output through a driver; modular C software; single-threaded logic prototype followed by event-queue-based concurrent integration; valid wall-clock time before PRNG seeding and game start; and requirement-linked verification.

**Review decision:** ☐ Approved  ☐ Approved with actions  ☐ Rework required  
**Reviewer(s):** ____________________  **Date:** __________  
**Actions / comments:** _______________________________________________

## References

1. *Project_Proposal_Sapir_Avrahami.pdf*, project folder: project overview, hardware, software components, multithreading, and scope.
2. *SysAnalysis1.pdf*, page 26: PDR purpose, timing, artifacts, and exit criteria.
3. *SysAnalysis1.pdf*, page 30: PDR workshop topics (functional description; non-functional requirements and constraints; project and hardware block diagrams; platform; critical components/BOM; software architecture; development stages; QA/verification).
4. *SysAnalysis1.pdf*, page 29: SDD architecture, design-decision, interface, and traceability concepts used to organize this preliminary design.
