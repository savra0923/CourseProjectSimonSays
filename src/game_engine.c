#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <gpiod.h>

#include "inc/simon_says.h"

static struct led leds[LED_COUNT] = {
    [LED_RED]    = {"Red", 10, NULL, 0},
    [LED_GREEN]  = {"Green", 22, NULL, 0},
    [LED_BLUE]   = {"Blue", 27, NULL, 0},
    [LED_YELLOW] = {"Yellow", 17, NULL, 0}
};

static struct button buttons[LED_COUNT] = {
    {"Red", 21, NULL, 0, LED_RED},
    {"Green", 20, NULL, 0, LED_GREEN},
    {"Blue", 16, NULL, 0, LED_BLUE},
    {"Yellow", 19, NULL, 0, LED_YELLOW}
};

static enum led_id *sequence = NULL;
static int sequence_length = 0;
static int sequence_capacity = 10;

/* Initialize all LED GPIOs */
static int initialize_leds(struct gpiod_chip *chip, struct led leds[])
{
    for(int i = 0; i < LED_COUNT; i++) 
    {

        leds[i].line = gpiod_chip_get_line(chip, leds[i].gpio);

        if(!leds[i].line) 
        {
            perror("Failed to get LED GPIO line");
            return -1;
        }

        if(gpiod_line_request_output(leds[i].line, CONSUMER, 0) < 0) 
        {
            perror("Failed to request LED GPIO");
            return -1;
        }
        leds[i].requested = 1;
    }

    return 0;
}

/* Initialize all button GPIOs */
static int initialize_buttons(struct gpiod_chip *chip, struct button buttons[])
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

/* Initialize buzzer */
static int initialize_buzzer(struct gpiod_chip *chip, struct gpiod_line **buzzer, int *buzzer_requested)
{
    *buzzer = gpiod_chip_get_line(chip, GPIO_BUZZER);

    if(!*buzzer) 
    {
        perror("Failed to get buzzer GPIO line");
        return -1;
    }

    if(gpiod_line_request_output(*buzzer, CONSUMER, 0) < 0) 
    {
        perror("Failed to request buzzer GPIO");
        return -1;
    }

    *buzzer_requested = 1;
    return 0;
}

int initialize_sequence(void)
{
    sequence = malloc(INITIAL_SEQUENCE_CAPACITY * sizeof(*sequence));

    if (sequence == NULL) {
        perror("Failed to allocate sequence");
        return -1;
    }

    sequence_capacity = INITIAL_SEQUENCE_CAPACITY;
    sequence_length = 0;

    return 0;
}

/* Turn an LED on or off */
static int set_led(struct led *led, int value)
{
    if(gpiod_line_set_value(led->line, value) < 0) 
    {
        perror("Failed to set LED GPIO");
        return -1;
    }

    return 0;
}

/* Activate buzzer for a specified duration */
static int beep(struct gpiod_line *buzzer, unsigned int duration_ms)
{
    if(gpiod_line_set_value(buzzer, 1) < 0) 
    {
        perror("Failed to activate buzzer");
        return -1;
    }
    usleep(duration_ms * 1000);

    if(gpiod_line_set_value(buzzer, 0) < 0) 
    {
        perror("Failed to deactivate buzzer");
        return -1;
    }
    return 0;
}

/* Play the sound associated with a color */
static int play_color_beep(struct gpiod_line *buzzer, enum led_id color)
{
    switch (color) 
    {
        case LED_RED:
            /* One short beep */
            return beep(buzzer, SHORT_BEEP_MS);

        case LED_GREEN:
            /* Two short beeps */
            if(beep(buzzer, SHORT_BEEP_MS) < 0)
                return -1;

            usleep(BEEP_GAP_MS * 1000);

            return beep(buzzer, SHORT_BEEP_MS);

        case LED_BLUE:
            /* One long beep */
            return beep(buzzer, LONG_BEEP_MS);

        case LED_YELLOW:
            /* Three short beeps */
            for (int i = 0; i < 3; i++) 
            {
                if(beep(buzzer, SHORT_BEEP_MS) < 0)
                    return -1;

                if(i < 2)
                    usleep(BEEP_GAP_MS * 1000);
            }

            return 0;

        default:
            fprintf(stderr, "Unknown color\n");
            return -1;
    }
}

/* Control the LED associated with a button */
static int set_button_led(const struct button *button, struct led leds[], int value)
{
    struct led *led = &leds[button->led_id];
    return set_led(led, value);
}

static int wait_for_button_release(struct button *button)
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

static int wait_for_button_press(struct button *button)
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

        if (value == 0)
        {
            usleep(DEBOUNCE_MS * 1000);

            value = gpiod_line_get_value(button->line);

            if (value < 0)
            {
                perror("Failed to read button GPIO");
                return -1;
            }

            if (value == 0)
                return 0;
        }

        usleep(POLL_INTERVAL_MS * 1000);
    }
}

static int game_end_animation(struct led leds[])
{
    for(int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;
        }

        usleep(400000);

        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(&leds[i], 0) < 0)
                return -1;
        }

        usleep(300000);
    }

    return 0;
}

static int game_start_animation(struct led leds[])
{
    /* First: Light each LED in order, twice */
    for (int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;

            usleep(200000);

            if(set_led(&leds[i], 0) < 0)
                return -1;

            usleep(100000);
        }
    }

    game_end_animation(leds);

    return 0;
}

static void cleanup(struct led leds[], struct button buttons[], struct gpiod_chip *chip, struct gpiod_line *buzzer, int buzzer_requested)
{
    for(int i = 0; i < LED_COUNT; i++) 
    {
        if(leds[i].requested) 
        {
            (void)gpiod_line_set_value(leds[i].line, 0);
            gpiod_line_release(leds[i].line);
            leds[i].requested = 0;
            leds[i].line = NULL;
        }

        if(buttons[i].requested) 
        {
            gpiod_line_release(buttons[i].line);
            buttons[i].requested = 0;
            buttons[i].line = NULL;
        }
    }

    if(buzzer_requested) 
    {
        (void)gpiod_line_set_value(buzzer, 0);
        gpiod_line_release(buzzer);
    }

    if(chip)
        gpiod_chip_close(chip);

    free(sequence);
    sequence = NULL;
    sequence_length = 0;
    sequence_capacity = 0;
}

static int initialize(struct led leds[], struct button buttons[], struct gpiod_chip **chip, struct gpiod_line **buzzer, int *buzzer_requested)
{
    *chip = gpiod_chip_open(CHIP_PATH);

    if(!*chip) 
    {
        perror("Failed to open GPIO chip");
        return -1;
    }

    if(initialize_leds(*chip, leds) < 0)
        return -1;

    if(initialize_buttons(*chip, buttons) < 0)
        return -1;

    if(initialize_buzzer(*chip, buzzer, buzzer_requested) < 0)
        return -1;

    if(initialize_sequence() < 0)
        return -1;

    return 0;
}

/* Turn on an LED by name for a specified duration */
int light_led(struct led leds[], const char *name, struct gpiod_line *buzzer, unsigned int duration_ms)
{
    for(int i = 0; i < LED_COUNT; i++) 
    {
        if(strcmp(leds[i].name, name) == 0) 
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;

            if(play_color_beep(buzzer, (enum led_id)i) < 0) 
            {
                set_led(&leds[i], 0);
                return -1;
            }

            usleep(duration_ms * 1000);

            return set_led(&leds[i], 0);
        }
    }
    fprintf(stderr, "LED '%s' not found\n", name);
    return -1;
}

int generate_sequence(void)
{
    if(sequence_length >= sequence_capacity) 
    {
        int new_capacity = sequence_capacity + 10;
        enum led_id *temp = realloc(sequence, new_capacity * sizeof(*sequence));

        if (temp == NULL) 
        {
            perror("Failed to resize sequence");
            return -1;
        }

        sequence = temp;
        sequence_capacity = new_capacity;
    }

    sequence[sequence_length] = rand() % LED_COUNT;
    sequence_length++;

    return 0;
}

int main(void)
{
    struct gpiod_chip *chip = NULL;
    struct gpiod_line *buzzer = NULL;
    int buzzer_requested = 0;
    int player_index = 0;

    srand((int)time(NULL));

    if(initialize(leds, buttons, &chip, &buzzer, &buzzer_requested) < 0) 
    {
        cleanup(leds, buttons, chip, buzzer, buzzer_requested);
        return EXIT_FAILURE;
    }

    if (game_start_animation(leds) < 0)
        goto shutdown_failure;

    printf("Simon Says - Game Started!\n");

    while (1)
    {
        /* Phase 1: Generate and display sequence */
        if (generate_sequence() < 0)
            goto shutdown_failure;

        printf("\nLevel: %u\n", sequence_length);

        for(int i = 0; i < sequence_length; i++)
        {
            if (light_led(leds, leds[sequence[i]].name, buzzer, 500) < 0)
                goto shutdown_failure;

            usleep(250000); /* Gap between colors */
        }

        /* Phase 2: Wait for player input */
        player_index = 0;

        while(player_index < sequence_length)
        {
            for(int i = 0; i < LED_COUNT; i++)
            {
                int value = gpiod_line_get_value(buttons[i].line);

                if(value < 0)
                    goto shutdown_failure;

                if(value == 0)
                {
                    if(wait_for_button_press(&buttons[i]) < 0)
                        goto shutdown_failure;

                    printf("%s button pressed\n", buttons[i].name);

                    if(buttons[i].led_id != sequence[player_index])
                    {
                        printf("Wrong answer! Game over.\n");
                        game_end_animation(leds);
                        goto game_over;
                    }

                    if(set_button_led(&buttons[i], leds, 1) < 0)
                        goto shutdown_failure;

                    if(play_color_beep(buzzer, buttons[i].led_id) < 0)
                        goto shutdown_failure;

                    if(set_button_led(&buttons[i], leds, 0) < 0)
                        goto shutdown_failure;

                    player_index++;

                    if(wait_for_button_release(&buttons[i]) < 0)
                        goto shutdown_failure;
                }
            }
            usleep(250000);
        }
    }

game_over:
    printf("Final score: %u\n", sequence_length - 1);

    cleanup(leds, buttons, chip, buzzer, buzzer_requested);
    return EXIT_SUCCESS;

shutdown_failure:
    cleanup(leds, buttons, chip, buzzer, buzzer_requested);
    return EXIT_FAILURE;
}
