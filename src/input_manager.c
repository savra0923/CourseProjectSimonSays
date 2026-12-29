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
        manager->is_down[i] = 0;
        manager->changed_at_ms[i] = 0;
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

/* Returns 1 if the button is down, 0 if it is up, -1 on an error */
static int read_button(struct input_manager *manager, enum led_id color)
{
    int value = gpiod_line_get_value(manager->lines[color]);

    if(value < 0)
    {
        print_and_log(LOG_ERR, "Failed to read button GPIO: %s", strerror(errno));
        return -1;
    }

    return value == 0;  /* pull-up: 0 means pressed */
}

/* Looks at the buttons once, without waiting.
   Holding a button counts as one press, because only a change from up to down counts.
   Returns NEW_PRESS, NO_PRESS, or -1 on an error */
int check_buttons(struct input_manager *manager, enum led_id *pressed)
{
    long now_ms = current_time_ms();

    for(int i = 0; i < LED_COUNT; i++)
    {
        int is_down = read_button(manager, (enum led_id)i);

        if(is_down < 0)
            return -1;

        if(is_down == manager->is_down[i])
        {
            manager->changed_at_ms[i] = 0;  /* nothing changed */
            continue;
        }

        if(manager->changed_at_ms[i] == 0)
            manager->changed_at_ms[i] = now_ms;

        if(now_ms - manager->changed_at_ms[i] < DEBOUNCE_MS)
            continue;  /* too early to know if it is a real change */

        manager->is_down[i] = is_down;
        manager->changed_at_ms[i] = 0;

        if(is_down)
        {
            *pressed = (enum led_id)i;
            return NEW_PRESS;
        }
    }

    return NO_PRESS;
}

/* Waits for a new press, up to timeout_ms.
   Returns NEW_PRESS, NO_PRESS if the time passed, or -1 on an error or a stop request */
int wait_for_button_press(struct input_manager *manager, enum led_id *pressed, int timeout_ms)
{
    long deadline_ms = current_time_ms() + timeout_ms;

    while(current_time_ms() < deadline_ms)
    {
        watchdog_beat(GAME);  /* waiting is normal, we are not stuck */

        if(stop_requested)
            return -1;

        int result = check_buttons(manager, pressed);
        if(result != NO_PRESS)
            return result;

        usleep(POLL_INTERVAL_MS * 1000);
    }

    return NO_PRESS;
}

/* A button that is already down now will not count as a new press */
int ignore_held_buttons(struct input_manager *manager)
{
    for(int i = 0; i < LED_COUNT; i++)
    {
        int is_down = read_button(manager, (enum led_id)i);

        if(is_down < 0)
            return -1;

        manager->is_down[i] = is_down;
        manager->changed_at_ms[i] = 0;
    }

    return 0;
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
