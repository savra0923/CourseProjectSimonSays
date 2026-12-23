#ifndef LED_MANAGER_H
#define LED_MANAGER_H

#include "simon_says.h"

struct led_manager {
    struct gpiod_line *lines[LED_COUNT];
    int requested[LED_COUNT];
};

int initialize_leds(struct gpiod_chip *chip, struct led_manager *manager);
int set_led(struct led_manager *manager, enum led_id color, int value);
const char *led_name(enum led_id color);
void cleanup_leds(struct led_manager *manager);

#endif
