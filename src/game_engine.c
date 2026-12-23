#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <gpiod.h>

#include "inc/simon_says.h"
#include "inc/sound_manager.h"
#include "inc/input_manager.h"
#include "inc/led_manager.h"

static enum led_id *sequence = NULL;
static int sequence_length = 0;
static int sequence_capacity = 10;
const char *end_reason = "";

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

static int game_end_animation(struct led_manager *leds, struct pwm_buzzer *buzzer)
{
    for(int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(leds, (enum led_id)i, 1) < 0)
                return -1;
        }

        if(play_tone(buzzer, 330, 400) < 0)
            return -1;

        usleep(400000);

        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(leds, (enum led_id)i, 0) < 0)
                return -1;
        }

        usleep(300000);
    }

    return 0;
}

static int game_start_animation(struct led_manager *leds, struct pwm_buzzer *buzzer)
{
    /* First: Light each LED in order, twice */
    for (int repeat = 0; repeat < 2; repeat++)
    {
        for(int i = 0; i < LED_COUNT; i++)
        {
            if(set_led(leds, (enum led_id)i, 1) < 0)
                return -1;

            if(play_color_sound(buzzer, (enum led_id)i) < 0)
                return -1;
            usleep(200000);

            if(set_led(leds, (enum led_id)i, 0) < 0)
                return -1;

            usleep(100000);
        }
    }

    game_end_animation(leds, buzzer);

    return 0;
}

static void cleanup(struct led_manager *leds, struct input_manager *inputs, struct gpiod_chip *chip, struct pwm_buzzer *buzzer)
{
    cleanup_buttons(inputs);
    cleanup_leds(leds);

    cleanup_buzzer(buzzer);

    if(chip)
        gpiod_chip_close(chip);

    free(sequence);
    sequence = NULL;
    sequence_length = 0;
    sequence_capacity = 0;
}

static int initialize(struct led_manager *leds, struct input_manager *inputs, struct gpiod_chip **chip, struct pwm_buzzer *buzzer)
{
    *chip = gpiod_chip_open(CHIP_PATH);

    if(!*chip) 
    {
        perror("Failed to open GPIO chip");
        return -1;
    }

    if(initialize_leds(*chip, leds) < 0)
        return -1;

    if(initialize_buttons(*chip, inputs) < 0)
        return -1;

    if(sound_manager_init(buzzer) < 0)
        return -1;

    if(initialize_sequence() < 0)
        return -1;

    return 0;
}

/* Turn on a color LED for a specified duration */
static int light_led(struct led_manager *leds, enum led_id color, struct pwm_buzzer *buzzer, unsigned int duration_ms)
{
    if(set_led(leds, color, 1) < 0)
        return -1;

    if(play_color_sound(buzzer, color) < 0) 
    {
        (void)set_led(leds, color, 0);
        return -1;
    }

    usleep(duration_ms * 1000);
    return set_led(leds, color, 0);
}

int generate_sequence(void)
{
    if(sequence_length >= sequence_capacity) 
    {
        int new_capacity = sequence_capacity + INITIAL_SEQUENCE_CAPACITY;
        enum led_id *temp = realloc(sequence, new_capacity * sizeof(*sequence));

        if(temp == NULL) 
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
    struct led_manager leds = {0};
    struct input_manager inputs = {0};
    int player_index = 0;

    srand((int)time(NULL));

    if(initialize(&leds, &inputs, &chip, &buzzer) < 0)
    {
        cleanup(&leds, &inputs, chip, &buzzer);
        return EXIT_FAILURE;
    }

    if(game_start_animation(&leds, &buzzer) < 0)
        goto shutdown_failure;

    printf("Simon Says - Game Started!\n");

    while(1)
    {
        /* Phase 1: Generate and display sequence */
        if(generate_sequence() < 0)
            goto shutdown_failure;

        printf("\nLevel: %u\n", sequence_length);

        for(int i = 0; i < sequence_length; i++)
        {
            if(light_led(&leds, sequence[i], &buzzer, 500) < 0)
                goto shutdown_failure;

            usleep(250000); /* Gap between colors */
        }

        /* Phase 2: Wait for player input */
        player_index = 0;

        while(player_index < sequence_length)
        {
            enum led_id pressed;

            int wait_result = wait_for_button_press(&inputs, &pressed, RESPONSE_TIMEOUT_MS);

            if(wait_result < 0)
                goto shutdown_failure;

            if(wait_result == BUTTON_TIMEOUT)
            {
                printf("Too slow! Game over.\n");
                end_reason = "timeout";
                if(game_end_animation(&leds, &buzzer) < 0)
                    goto shutdown_failure;

                goto game_over;
            }

            printf("%s button pressed\n", led_name(pressed));

            if(pressed != sequence[player_index])
            {
                printf("Wrong answer! Game over.\n");
                end_reason = "wrong button";
                if(game_end_animation(&leds, &buzzer) < 0)
                    goto shutdown_failure;

                goto game_over;
            }

            if(set_led(&leds, pressed, 1) < 0)
                goto shutdown_failure;

            if(play_color_sound(&buzzer, pressed) < 0)
                goto shutdown_failure;

            if(set_led(&leds, pressed, 0) < 0)
                goto shutdown_failure;

            player_index++;

            if(wait_for_button_release(&inputs, pressed) < 0)
                goto shutdown_failure;

            usleep(250000);
        }
    }

game_over:
    printf("Final score: %u\n", sequence_length - 1);

    cleanup(&leds, &inputs, chip, &buzzer);
    return EXIT_SUCCESS;

shutdown_failure:
    cleanup(&leds, &inputs, chip, &buzzer);
    return EXIT_FAILURE;
}
