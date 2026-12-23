#include <stdio.h>

#include "inc/led_manager.h"

static const unsigned int led_gpios[LED_COUNT] = {10, 22, 27, 17};
static const char *const led_names[LED_COUNT] = {
    "Red", "Green", "Blue", "Yellow"
};

int initialize_leds(struct gpiod_chip *chip, struct led_manager *manager)
{
    if(chip == NULL || manager == NULL) 
    {
        fprintf(stderr, "initialize_leds: invalid argument\n");
        return -1;
    }

    for(int i = 0; i < LED_COUNT; i++) 
    {
        manager->lines[i] = NULL;
        manager->requested[i] = 0;
    }

    for(int i = 0; i < LED_COUNT; i++) 
    {
        manager->lines[i] = gpiod_chip_get_line(chip, led_gpios[i]);
        if(manager->lines[i] == NULL) 
        {
            perror("Failed to get LED GPIO line");
            cleanup_leds(manager);
            return -1;
        }

        if(gpiod_line_request_output(manager->lines[i], CONSUMER, 0) < 0) 
        {
            perror("Failed to request LED GPIO");
            manager->lines[i] = NULL;
            cleanup_leds(manager);
            return -1;
        }
        manager->requested[i] = 1;
    }

    return 0;
}

int set_led(struct led_manager *manager, enum led_id color, int value)
{
    if(manager == NULL || color < LED_RED || color >= LED_COUNT || (value != 0 && value != 1) || !manager->requested[color]) 
    {
        fprintf(stderr, "set_led: invalid LED or output value\n");
        return -1;
    }

    if(gpiod_line_set_value(manager->lines[color], value) < 0) 
    {
        perror("Failed to set LED GPIO");
        return -1;
    }

    return 0;
}

const char *led_name(enum led_id color)
{
    if(color < LED_RED || color >= LED_COUNT)
        return "Unknown";

    return led_names[color];
}

void cleanup_leds(struct led_manager *manager)
{
    if (manager == NULL)
        return;

    for (int i = 0; i < LED_COUNT; i++) 
    {
        if(!manager->requested[i])
            continue;

        (void)gpiod_line_set_value(manager->lines[i], 0);
        gpiod_line_release(manager->lines[i]);
        manager->requested[i] = 0;
        manager->lines[i] = NULL;
    }
}
