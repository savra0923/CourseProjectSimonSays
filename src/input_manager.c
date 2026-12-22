#include "inc/input_manager.h"

int initialize_buttons(struct gpiod_chip *chip, struct button buttons[])
{
    for(int i = 0; i < LED_COUNT; i++)
    {
        buttons[i].line = gpiod_chip_get_line(chip, buttons[i].gpio);

        if(!buttons[i].line) 
        {
            perror("Failed to get button GPIO line");
            return -1;
        }

        if(gpiod_line_request_input_flags(buttons[i].line, CONSUMER, GPIOD_LINE_REQUEST_FLAG_BIAS_PULL_UP) < 0) 
        {
            perror("Failed to request button GPIO");
            return -1;
        }
        buttons[i].requested = 1;
    }

    return 0;
}

int wait_for_button_release(struct button *button)
{
    int value;

    while (1)
    {
        value = gpiod_line_get_value(button->line);

        if (value < 0)
        {
            perror("Failed to read button GPIO");
            return -1;
        }

        if (value == 1)
        {
            usleep(DEBOUNCE_MS * 1000);

            value = gpiod_line_get_value(button->line);

            if (value < 0)
            {
                perror("Failed to read button GPIO");
                return -1;
            }

            if (value == 1)
                return 0;
        }

        usleep(POLL_INTERVAL_MS * 1000);
    }
}

int wait_for_button_press(struct button buttons[], enum led_id *pressed)
{
    if (buttons == NULL || pressed == NULL)
        return -1;

    while (1)
    {
        for (int i = 0; i < LED_COUNT; i++)
        {
            int value = gpiod_line_get_value(buttons[i].line);

            if (value < 0)
            {
                perror("Failed to read button GPIO");
                return -1;
            }

            if (value == 0)  /* pressed: buttons use pull-ups */
            {
                usleep(DEBOUNCE_MS * 1000);

                value = gpiod_line_get_value(buttons[i].line);

                if (value < 0)
                {
                    perror("Failed to read button GPIO");
                    return -1;
                }

                if (value == 0)
                {
                    *pressed = buttons[i].led_id;
                    return 0;
                }
            }
        }

        usleep(POLL_INTERVAL_MS * 1000);
    }
}
