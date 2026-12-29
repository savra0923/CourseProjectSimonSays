#ifndef WATCHDOG_H
#define WATCHDOG_H

/* Each of these must say "I am alive" regularly, by calling watchdog_beat() */
enum watched {
    GAME,              /* watched by the watchdog thread */
    WATCHDOG_THREAD,   /* watched by the main process */
    WATCHED_COUNT
};

/* No beat for this long = stuck. Must be longer than anything the game normally does
   without a beat (the longest is the start animation, about 6 seconds) */
#define GAME_TIMEOUT_MS 10000
#define WATCHDOG_THREAD_TIMEOUT_MS 20000

int watchdog_init(void);
void watchdog_beat(enum watched who);
int watchdog_is_stuck(enum watched who, long timeout_ms);

/* The thread that watches the game */
int start_watchdog_thread(void);
void stop_watchdog_thread(void);

#endif
