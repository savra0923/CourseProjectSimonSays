/* inc/input_manager.h */
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <gpiod.h>
#include "simon_says.h"


int initialize_buttons(struct gpiod_chip *chip, struct button buttons[]);
int wait_for_button_release(struct button *button);
int wait_for_button_press(struct button buttons[], enum led_id *pressed);

#endif