#ifndef WATCHDOG_H
#define WATCHDOG_H

/* Each of these must say "I am alive" regularly, by calling watchdog_beat() */
enum watched {
    INPUT_THREAD,   /* watched by the game process */
    GAME_THREAD,    /* watched by the game process */
    GAME_PROCESS,   /* watched by the main process */
    WATCHED_COUNT
};

/* No beat for this long = stuck. Must be longer than anything they normally do
   without a beat (the longest is the start animation, about 6 seconds) */
#define THREAD_TIMEOUT_MS 10000
#define PROCESS_TIMEOUT_MS 20000

int watchdog_init(void);
void watchdog_beat(enum watched who);
int watchdog_is_stuck(enum watched who, long timeout_ms);

#endif
