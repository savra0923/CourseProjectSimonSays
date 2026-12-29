#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "inc/input_manager.h"
#include "inc/logger.h"
#include "inc/watchdog.h"

static const unsigned int button_gpios[LED_COUNT] = {21, 20, 16, 19};

long current_time_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

int initialize_buttons(struct gpiod_chip *chip, struct input_manager *manager)
{
    if(chip == NULL || manager == NULL) 
    {
        print_and_log(LOG_ERR, "initialize_buttons: invalid argument");
        return -1;
    }

    for(int i = 0; i < LED_COUNT; i++) 
    {
        manager->lines[i] = NULL;
        manager->requested[i] = 0;
    }

    for (int i = 0; i < LED_COUNT; i++) 
    {
        manager->lines[i] = gpiod_chip_get_line(chip, button_gpios[i]);
        if (manager->lines[i] == NULL) 
        {
            print_and_log(LOG_ERR, "Failed to get button GPIO line: %s", strerror(errno));
            cleanup_buttons(manager);
            return -1;
        }

        if (gpiod_line_request_input_flags(manager->lines[i], CONSUMER, GPIOD_LINE_REQUEST_FLAG_BIAS_PULL_UP) < 0) 
        {
            print_and_log(LOG_ERR, "Failed to request button GPIO: %s", strerror(errno));
            manager->lines[i] = NULL;
            cleanup_buttons(manager);
            return -1;
        }
        manager->requested[i] = 1;
    }

    return 0;
}

int wait_for_button_release(struct input_manager *manager, enum led_id color)
{
    if(manager == NULL || color < LED_RED || color >= LED_COUNT ||
        !manager->requested[color])
    {
        print_and_log(LOG_ERR, "wait_for_button_release: invalid button");
        return -1;
    }

    while(!stop_requested)
    {
        watchdog_beat(INPUT_THREAD);

        int value = gpiod_line_get_value(manager->lines[color]);
        if(value < 0) 
        {
            print_and_log(LOG_ERR, "Failed to read button GPIO: %s", strerror(errno));
            return -1;
        }

        if(value == 1) 
        {
            usleep(DEBOUNCE_MS * 1000);
            value = gpiod_line_get_value(manager->lines[color]);
            if(value < 0) 
            {
                print_and_log(LOG_ERR, "Failed to read button GPIO: %s", strerror(errno));
                return -1;
            }
            if(value == 1)
                return 0;
        }

        usleep(POLL_INTERVAL_MS * 1000);
    }

    return -1;  /* asked to stop */
}

int wait_for_button_press(struct input_manager *manager, enum led_id *pressed)
{
    if(manager == NULL || pressed == NULL)
        return -1;

    while(!stop_requested)
    {
        watchdog_beat(INPUT_THREAD);

        for(int i = 0; i < LED_COUNT; i++) 
        {
            if(!manager->requested[i])
            {
                print_and_log(LOG_ERR, "wait_for_button_press: button %d is not initialized", i);
                return -1;
            }

            int value = gpiod_line_get_value(manager->lines[i]);
            if(value < 0) 
            {
                print_and_log(LOG_ERR, "Failed to read button GPIO: %s", strerror(errno));
                return -1;
            }

            if(value == 0) 
            {
                usleep(DEBOUNCE_MS * 1000);
                value = gpiod_line_get_value(manager->lines[i]);
                if(value < 0) 
                {
                    print_and_log(LOG_ERR, "Failed to read button GPIO: %s", strerror(errno));
                    return -1;
                }

                if(value == 0) 
                {
                    *pressed = (enum led_id)i;
                    return 0;
                }
            }
        }

        usleep(POLL_INTERVAL_MS * 1000);
    }

    return -1;  /* asked to stop */
}

void cleanup_buttons(struct input_manager *manager)
{
    if(manager == NULL)
        return;

    for(int i = 0; i < LED_COUNT; i++) 
    {
        if(!manager->requested[i])
            continue;

        gpiod_line_release(manager->lines[i]);
        manager->requested[i] = 0;
        manager->lines[i] = NULL;
    }
}
