#ifndef SIMON_SAYS_H
#define SIMON_SAYS_H

#include <gpiod.h>

#define CHIP_PATH "/dev/gpiochip0"
#define GPIO_BUZZER 12
#define CONSUMER "simon_says"

#define SHORT_BEEP_MS 100
#define LONG_BEEP_MS 400
#define BEEP_GAP_MS 100
#define DEBOUNCE_MS 20
#define POLL_INTERVAL_MS 10

#define INITIAL_SEQUENCE_CAPACITY 10

enum led_id {
    LED_RED,
    LED_GREEN,
    LED_BLUE,
    LED_YELLOW,
    LED_COUNT
};

struct led {
    const char *name;
    unsigned int gpio;
    struct gpiod_line *line;
    int requested;
};

struct button {
    const char *name;
    unsigned int gpio;
    struct gpiod_line *line;
    int requested;
    enum led_id led_id;
};

#endif
