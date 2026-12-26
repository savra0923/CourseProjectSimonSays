#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <gpiod.h>

#include "inc/simon_says.h"
#include "inc/sound_manager.h"
#include "inc/input_manager.h"
#include "inc/led_manager.h"
#include "inc/logger.h"
#include "inc/stats_manager.h"

static enum led_id *sequence = NULL;
static int sequence_length = 0;
static int sequence_capacity = 10;
const char *end_reason = "";

volatile sig_atomic_t stop_requested = 0;

int initialize_sequence(void)
{
    sequence = malloc(INITIAL_SEQUENCE_CAPACITY * sizeof(*sequence));

    if (sequence == NULL) {
        print_and_log(LOG_ERR, "Failed to allocate sequence: %s", strerror(errno));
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
        print_and_log(LOG_ERR, "Failed to open GPIO chip: %s", strerror(errno));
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

    syslog(LOG_INFO, "Game initialization complete.");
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
            print_and_log(LOG_ERR, "Failed to resize sequence: %s", strerror(errno));
            return -1;
        }

        sequence = temp;
        sequence_capacity = new_capacity;
    }

    sequence[sequence_length] = rand() % LED_COUNT;
    sequence_length++;

    return 0;
}

/* Runs when we receive SIGTERM (init.d stop) or SIGINT (Ctrl+C) */
static void handle_stop_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

/* After power on the clock says 1970 until NTP sets it */
static void wait_for_valid_clock(void)
{
    for(int seconds = 0; time(NULL) < EARLIEST_VALID_TIME; seconds++)
    {
        if(stop_requested)
            return;

        if(seconds == MAX_CLOCK_WAIT_SECONDS)
        {
            print_and_log(LOG_ERR, "The clock is not set, dates will be wrong");
            return;
        }

        sleep(1);
    }
}

/* Plays one game. Returns 0 when it ends normally, -1 on an error or a stop request */
static int play_game(struct led_manager *leds, struct input_manager *inputs, struct pwm_buzzer *buzzer)
{
    struct run_stats run = {0};
    int player_index = 0;

    sequence_length = 0;

    if(game_start_animation(leds, buzzer) < 0)
        return -1;

    print_and_log(LOG_INFO, "Simon Says - Game Started!");

    while(1)
    {
        /* Phase 1: Generate and display sequence */
        if(generate_sequence() < 0)
            return -1;

        print_and_log(LOG_INFO, "Level: %d", sequence_length);

        for(int i = 0; i < sequence_length; i++)
        {
            if(light_led(leds, sequence[i], buzzer, 500) < 0)
                return -1;

            usleep(250000); /* Gap between colors */
        }

        /* Phase 2: Wait for player input */
        player_index = 0;

        while(player_index < sequence_length)
        {
            enum led_id pressed;

            long wait_started_ms = current_time_ms();
            int wait_result = wait_for_button_press(inputs, &pressed, RESPONSE_TIMEOUT_MS);

            if(wait_result < 0)
                return -1;

            if(wait_result == BUTTON_TIMEOUT)
            {
                print_and_log(LOG_INFO, "Too slow! Game over.");
                end_reason = "timeout";
                if(game_end_animation(leds, buzzer) < 0)
                    return -1;

                goto game_over;
            }

            long reaction_ms = current_time_ms() - wait_started_ms;
            syslog(LOG_INFO, "%s button pressed after %ld ms", led_name(pressed), reaction_ms);

            /* Show the pressed color, right or wrong */
            if(set_led(leds, pressed, 1) < 0)
                return -1;

            if(play_color_sound(buzzer, pressed) < 0)
                return -1;

            if(set_led(leds, pressed, 0) < 0)
                return -1;

            if(pressed != sequence[player_index])
            {
                usleep(250000);  /* a short gap before the game over animation */
                print_and_log(LOG_INFO, "Wrong answer! Game over.");
                end_reason = "wrong button";
                if(game_end_animation(leds, buzzer) < 0)
                    return -1;

                /* so a held button does not start the next game */
                if(wait_for_button_release(inputs, pressed) < 0)
                    return -1;

                goto game_over;
            }

            add_reaction_time(&run, reaction_ms);
            player_index++;

            if(wait_for_button_release(inputs, pressed) < 0)
                return -1;

            usleep(250000);
        }
    }

game_over:
    run.score = sequence_length - 1;
    run.end_reason = end_reason;

    print_and_log(LOG_INFO, "Game over: reason=%s, final score=%d, average reaction=%ld ms, fastest=%ld ms",
                  run.end_reason, run.score, average_reaction_ms(&run), run.fastest_reaction_ms);
    save_stats(&run);

    return 0;
}

int main(void)
{
    struct gpiod_chip *chip = NULL;
    struct pwm_buzzer buzzer = {0};
    struct led_manager leds = {0};
    struct input_manager inputs = {0};
    struct sigaction stop_action = {0};
    int exit_code = EXIT_SUCCESS;

    /* Messages between games go to the system log, not to a game's log */
    openlog("simon_says", LOG_PID, LOG_USER);

    stop_action.sa_handler = handle_stop_signal;
    sigaction(SIGTERM, &stop_action, NULL);
    sigaction(SIGINT, &stop_action, NULL);

    if(initialize(&leds, &inputs, &chip, &buzzer) < 0)
    {
        print_and_log(LOG_ERR, "Game could not start");
        cleanup(&leds, &inputs, chip, &buzzer);
        closelog();
        return EXIT_FAILURE;
    }

    wait_for_valid_clock();
    srand((int)time(NULL));

    while(!stop_requested)
    {
        enum led_id pressed;

        print_and_log(LOG_INFO, "Press any button to start");

        if(wait_for_button_press(&inputs, &pressed, WAIT_FOREVER) < 0 ||
           wait_for_button_release(&inputs, pressed) < 0)
            break;

        delete_old_logs();
        closelog();
        open_game_log();  /* this game gets its own log file */
        int game_result = play_game(&leds, &inputs, &buzzer);
        if(game_result < 0 && stop_requested)
            print_and_log(LOG_INFO, "Game stopped before it ended");
        closelog();
        openlog("simon_says", LOG_PID, LOG_USER);

        if(game_result < 0)
            break;
    }

    /* We only get here after a stop request or an error */
    if(stop_requested)
    {
        print_and_log(LOG_INFO, "Stopped");
        stop_requested = 0;  /* otherwise the animation would end immediately */
        game_end_animation(&leds, &buzzer);
    }
    else
    {
        print_and_log(LOG_ERR, "Game stopped because of an error");
        exit_code = EXIT_FAILURE;
    }

    cleanup(&leds, &inputs, chip, &buzzer);
    closelog();
    return exit_code;
}
