/* inc/input_manager.h */
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdio.h>
#include <stdlib.h>
#include <gpiod.h>
#include "simon_says.h"

struct led leds[LED_COUNT] = {
    [LED_RED]    = {"Red", 10, NULL, 0},
    [LED_GREEN]  = {"Green", 22, NULL, 0},
    [LED_BLUE]   = {"Blue", 27, NULL, 0},
    [LED_YELLOW] = {"Yellow", 17, NULL, 0}
};

struct button buttons[LED_COUNT] = {
    {"Red", 21, NULL, 0, LED_RED},
    {"Green", 20, NULL, 0, LED_GREEN},
    {"Blue", 16, NULL, 0, LED_BLUE},
    {"Yellow", 19, NULL, 0, LED_YELLOW}
};

struct input_manager 
{
    struct gpiod_line *lines[LED_COUNT];
    int requested[LED_COUNT];
};

int input_manager_init(struct input_manager *input, struct gpiod_chip *chip);
int initialize_buttons(struct gpiod_chip *chip, struct button buttons[])
int wait_for_button_release(struct button *button);
int wait_for_button_press(struct button *button);
void input_manager_cleanup(struct input_manager *input);

#endif