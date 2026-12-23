/* inc/input_manager.h */
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include "simon_says.h"

#define BUTTON_TIMEOUT 1

struct input_manager {
    struct gpiod_line *lines[LED_COUNT];
    int requested[LED_COUNT];
};

int initialize_buttons(struct gpiod_chip *chip, struct input_manager *manager);
int wait_for_button_release(struct input_manager *manager, enum led_id color);
int wait_for_button_press(struct input_manager *manager, enum led_id *pressed, int timeout_ms);
long current_time_ms(void);
void cleanup_buttons(struct input_manager *manager);

#endif
