#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <errno.h>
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

static int write_pwm_value(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY);

    if(fd < 0) 
    {
        perror(path);
        return -1;
    }

    if(write(fd, value, strlen(value)) < 0) 
    {
        perror(path);
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

static int play_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz, unsigned int duration_ms)
{
    char path[160];
    char value[32];

    if(frequency_hz == 0)
        return -1;

    unsigned int period_ns = 1000000000U / frequency_hz;
    unsigned int duty_ns = period_ns / 2;

    /* Disable PWM before changing its configuration */
    snprintf(path, sizeof(path), "%s/enable", buzzer->path);

    if(write_pwm_value(path, "0") < 0)
        return -1;

    /* Set duty cycle to zero before changing period */
    snprintf(path, sizeof(path), "%s/duty_cycle", buzzer->path);

    if(write_pwm_value(path, "0") < 0)
        return -1;

    /* Set frequency */
    snprintf(path, sizeof(path), "%s/period", buzzer->path);
    snprintf(value, sizeof(value), "%u", period_ns);

    if(write_pwm_value(path, value) < 0)
        return -1;

    /* Set 50% duty cycle */
    snprintf(path, sizeof(path), "%s/duty_cycle", buzzer->path);
    snprintf(value, sizeof(value), "%u", duty_ns);

    if(write_pwm_value(path, value) < 0)
        return -1;

    /* Start sound */
    snprintf(path, sizeof(path), "%s/enable", buzzer->path);

    if(write_pwm_value(path, "1") < 0)
        return -1;

    usleep(duration_ms * 1000);

    /* Stop sound */
    return write_pwm_value(path, "0");
}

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
static int initialize_buzzer(struct pwm_buzzer *buzzer)
{
    char path[128];

    snprintf(path, sizeof(path), "%s/pwm%d", PWM_CHIP_PATH, PWM_CHANNEL);

    if(access(path, F_OK) != 0) 
    {
        snprintf(path, sizeof(path), "%s/export", PWM_CHIP_PATH);

        char channel[16];
        snprintf(channel, sizeof(channel), "%d", PWM_CHANNEL);

        if(write_pwm_value(path, channel) < 0)
            return -1;

        buzzer->exported = 1;
    }

    snprintf(buzzer->path, sizeof(buzzer->path), "%s/pwm%d", PWM_CHIP_PATH, PWM_CHANNEL);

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

/* Play the sound associated with a color */
static int play_color_sound(struct pwm_buzzer *buzzer, enum led_id color)
{
    switch (color)
    {
        case LED_RED:
            return play_tone(buzzer, 440, 200);

        case LED_GREEN:
            return play_tone(buzzer, 523, 200);

        case LED_BLUE:
            return play_tone(buzzer, 659, 200);

        case LED_YELLOW:
            return play_tone(buzzer, 784, 200);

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

static int game_end_animation(struct led leds[], struct pwm_buzzer *buzzer)
{
    for(int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;
        }

        if(play_tone(buzzer, 330, 400) < 0)
            return -1;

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

static int game_start_animation(struct led leds[], struct pwm_buzzer *buzzer)
{
    /* First: Light each LED in order, twice */
    for (int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;

            if(play_color_sound(buzzer, (enum led_id)i) < 0)
                return -1;
            usleep(200000);

            if(set_led(&leds[i], 0) < 0)
                return -1;

            usleep(100000);
        }
    }

    game_end_animation(leds, buzzer);

    return 0;
}

static void cleanup_buzzer(struct pwm_buzzer *buzzer)
{
    char path[160];

    snprintf(path, sizeof(path), "%s/enable", buzzer->path);
    (void)write_pwm_value(path, "0");

    if (buzzer->exported) {
        snprintf(path, sizeof(path), "%s/unexport", PWM_CHIP_PATH);
        (void)write_pwm_value(path, "0");
    }
}

static void cleanup(struct led leds[], struct button buttons[], struct gpiod_chip *chip, struct pwm_buzzer *buzzer)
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

    cleanup_buzzer(buzzer);

    if(chip)
        gpiod_chip_close(chip);

    free(sequence);
    sequence = NULL;
    sequence_length = 0;
    sequence_capacity = 0;
}

static int initialize(struct led leds[], struct button buttons[], struct gpiod_chip **chip, struct pwm_buzzer *buzzer)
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

    if(initialize_buzzer(buzzer) < 0)
        return -1;

    if(initialize_sequence() < 0)
        return -1;

    return 0;
}

/* Turn on an LED by name for a specified duration */
int light_led(struct led leds[], const char *name, struct pwm_buzzer *buzzer, unsigned int duration_ms)
{
    for(int i = 0; i < LED_COUNT; i++) 
    {
        if(strcmp(leds[i].name, name) == 0) 
        {
            if(set_led(&leds[i], 1) < 0)
                return -1;

            if(play_color_sound(buzzer, (enum led_id)i)) 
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
    struct pwm_buzzer buzzer = {0};
    int player_index = 0;

    srand((int)time(NULL));

    if (initialize(leds, buttons, &chip, &buzzer) < 0)
    {
        cleanup(leds, buttons, chip, &buzzer);
        return EXIT_FAILURE;
    }

    if (game_start_animation(leds, &buzzer) < 0)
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
            if (light_led(leds, leds[sequence[i]].name, &buzzer, 500) < 0)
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
                        game_end_animation(leds, &buzzer);
                        goto game_over;
                    }

                    if(set_button_led(&buttons[i], leds, 1) < 0)
                        goto shutdown_failure;

                    if(play_color_sound(&buzzer, buttons[i].led_id) < 0)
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

    cleanup(leds, buttons, chip, &buzzer);
    return EXIT_SUCCESS;

shutdown_failure:
    cleanup(leds, buttons, chip, &buzzer);
    return EXIT_FAILURE;
}
