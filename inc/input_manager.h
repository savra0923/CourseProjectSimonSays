/* inc/input_manager.h */
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include "simon_says.h"

#define NO_PRESS 0
#define NEW_PRESS 1

struct input_manager {
    struct gpiod_line *lines[LED_COUNT];
    int requested[LED_COUNT];
    int is_down[LED_COUNT];         /* 1 = this button is held down now */
    long changed_at_ms[LED_COUNT];  /* when it started to change, 0 = it is not changing */
};

int initialize_buttons(struct gpiod_chip *chip, struct input_manager *manager);
int check_buttons(struct input_manager *manager, enum led_id *pressed);
int wait_for_button_press(struct input_manager *manager, enum led_id *pressed, int timeout_ms);
int ignore_held_buttons(struct input_manager *manager);
long current_time_ms(void);
void cleanup_buttons(struct input_manager *manager);

#endif
