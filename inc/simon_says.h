#ifndef SIMON_SAYS_H
#define SIMON_SAYS_H

#include <gpiod.h>
#include <signal.h>
#include <stdatomic.h>

#define CHIP_PATH "/dev/gpiochip0"
#define CONSUMER "simon_says"

#define SHORT_BEEP_MS 100
#define LONG_BEEP_MS 400
#define BEEP_GAP_MS 100
#define DEBOUNCE_MS 20
#define POLL_INTERVAL_MS 10

#define INITIAL_SEQUENCE_CAPACITY 5
#define RESPONSE_TIMEOUT_MS 5000
#define IDLE_WAIT_MS 1000

#define EARLIEST_VALID_TIME 1767225600  /* 2026-01-01: an earlier clock is not set yet */
#define MAX_CLOCK_WAIT_SECONDS 10

/* Becomes 1 when we are asked to stop (init.d stop, or Ctrl+C).
   atomic: it is safe to use from several threads and from the signal handler */
extern atomic_int stop_requested;

enum led_id {
    LED_RED,
    LED_GREEN,
    LED_BLUE,
    LED_YELLOW,
    LED_COUNT
};

#endif
