#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <gpiod.h>

#include "inc/game_engine.h"
#include "inc/watchdog.h"
#include "inc/logger.h"

static enum led_id *sequence = NULL;
static int sequence_length = 0;
static int sequence_capacity = 10;

int initialize_sequence(void)
{
    sequence = malloc(INITIAL_SEQUENCE_CAPACITY * sizeof(*sequence));

    if(sequence == NULL) 
    {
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

    syslog(LOG_INFO, "LEDs are ready");

    if(initialize_buttons(*chip, inputs) < 0)
        return -1;

    syslog(LOG_INFO, "Buttons are ready");

    if(sound_manager_init(buzzer) < 0)
        return -1;

    syslog(LOG_INFO, "Buzzer is ready");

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
    syslog(LOG_INFO, "New color in the sequence: %s", led_name(sequence[sequence_length]));
    sequence_length++;

    return 0;
}

/* After power on the clock says 1970 until NTP sets it */
static void wait_for_valid_clock(void)
{
    if(time(NULL) >= EARLIEST_VALID_TIME)
        return;

    syslog(LOG_INFO, "Waiting for the clock to be set");

    for(int seconds = 0; time(NULL) < EARLIEST_VALID_TIME; seconds++)
    {
        watchdog_beat(GAME);  /* waiting here is normal, we are not stuck */

        if(stop_requested)
            return;

        if(seconds == MAX_CLOCK_WAIT_SECONDS)
        {
            print_and_log(LOG_ERR, "The clock is not set, dates will be wrong");
            return;
        }

        sleep(1);
    }

    syslog(LOG_INFO, "The clock is set");
}

/* ---- The states. Each function does its job and returns the next state ---- */

static enum game_state idle(struct simon_game *game)
{
    int wait_result;

    print_and_log(LOG_INFO, "Press any button to start");

    /* A button held since the last game does not start a new one */
    if(ignore_held_buttons(&game->inputs) < 0)
        return STATE_EXIT;

    do
    {
        wait_result = wait_for_button_press(&game->inputs, &game->pressed, IDLE_WAIT_MS);
    } while(wait_result == NO_PRESS);

    if(wait_result < 0)
        return STATE_EXIT;

    return STATE_START_GAME;
}

static enum game_state start_game(struct simon_game *game)
{
    delete_old_logs();
    closelog();
    open_game_log();  /* this game gets its own log file */

    /* Forget the previous game */
    memset(&game->run, 0, sizeof(game->run));
    sequence_length = 0;

    if(game_start_animation(&game->leds, &game->buzzer) < 0)
        return STATE_EXIT;

    print_and_log(LOG_INFO, "Simon Says - Game Started!");
    return STATE_SHOW_SEQUENCE;
}

static enum game_state show_sequence(struct simon_game *game)
{
    if(generate_sequence() < 0)
        return STATE_EXIT;

    print_and_log(LOG_INFO, "Level: %d", sequence_length);

    for(int i = 0; i < sequence_length; i++)
    {
        watchdog_beat(GAME);  /* a long sequence takes a long time */

        if(light_led(&game->leds, sequence[i], &game->buzzer, 500) < 0)
            return STATE_EXIT;

        usleep(250000); /* Gap between colors */
    }

    /* Ignore presses made during the sequence */
    game->has_next_press = 0;
    if(ignore_held_buttons(&game->inputs) < 0)
        return STATE_EXIT;

    game->player_index = 0;
    return STATE_WAIT_FOR_INPUT;
}

static enum game_state wait_for_input(struct simon_game *game)
{
    if(game->has_next_press)  /* pressed while the last color was still showing */
    {
        game->pressed = game->next_press;
        game->has_next_press = 0;
        game->reaction_ms = 0;
    }
    else
    {
        long wait_started_ms = current_time_ms();
        int wait_result = wait_for_button_press(&game->inputs, &game->pressed, RESPONSE_TIMEOUT_MS);

        if(wait_result < 0)
            return STATE_EXIT;

        if(wait_result == NO_PRESS)
        {
            print_and_log(LOG_INFO, "Too slow! Game over.");
            syslog(LOG_INFO, "No press in %d ms, expected %s",
                   RESPONSE_TIMEOUT_MS, led_name(sequence[game->player_index]));
            game->run.end_reason = "timeout";
            return STATE_GAME_OVER;
        }

        game->reaction_ms = current_time_ms() - wait_started_ms;
    }

    syslog(LOG_INFO, "%s button pressed after %ld ms", led_name(game->pressed), game->reaction_ms);
    return STATE_CHECK_INPUT;
}

/* Waits, but stops waiting if the player already presses the next button.
   This way a fast player is never ignored */
static int wait_or_next_press(struct simon_game *game, int duration_ms)
{
    if(game->has_next_press)
        return 0;

    int wait_result = wait_for_button_press(&game->inputs, &game->next_press, duration_ms);
    if(wait_result < 0)
        return -1;

    game->has_next_press = (wait_result == NEW_PRESS);
    return 0;
}

/* Light and sound of the button that was pressed */
static int show_pressed_color(struct simon_game *game)
{
    if(set_led(&game->leds, game->pressed, 1) < 0 ||
       start_color_sound(&game->buzzer, game->pressed) < 0)
        return -1;

    if(wait_or_next_press(game, COLOR_SOUND_MS) < 0)
        return -1;

    if(stop_tone(&game->buzzer) < 0)
        return -1;

    return set_led(&game->leds, game->pressed, 0);
}

static enum game_state check_input(struct simon_game *game)
{
    /* Show the pressed color, right or wrong */
    if(show_pressed_color(game) < 0)
        return STATE_EXIT;

    if(game->pressed != sequence[game->player_index])
    {
        usleep(250000);  /* a short gap before the game over animation */
        print_and_log(LOG_INFO, "Wrong answer! Game over.");
        syslog(LOG_INFO, "Expected %s, but %s was pressed",
               led_name(sequence[game->player_index]), led_name(game->pressed));
        game->run.end_reason = "wrong button";
        return STATE_GAME_OVER;
    }

    add_reaction_time(&game->run, game->reaction_ms);
    game->player_index++;
    syslog(LOG_INFO, "Correct (%d of %d)", game->player_index, sequence_length);

    if(game->player_index == sequence_length)
    {
        usleep(250000);
        return STATE_SHOW_SEQUENCE;   /* finished this level */
    }

    if(wait_or_next_press(game, 250) < 0)
        return STATE_EXIT;

    return STATE_WAIT_FOR_INPUT;      /* more colors to press */
}

static enum game_state game_over(struct simon_game *game)
{
    if(game_end_animation(&game->leds, &game->buzzer) < 0)
        return STATE_EXIT;

    game->run.score = sequence_length - 1;
    print_and_log(LOG_INFO, "Game over: reason=%s, final score=%d, average reaction=%ld ms, fastest=%ld ms",
                  game->run.end_reason, game->run.score,
                  average_reaction_ms(&game->run), game->run.fastest_reaction_ms);
    if(save_stats(&game->run) == 0)
        syslog(LOG_INFO, "Statistics saved");
    else
        print_and_log(LOG_ERR, "The statistics of this game were not saved");

    /* Messages between games go to the system log again */
    closelog();
    openlog("simon_says", LOG_PID, LOG_USER);
    return STATE_IDLE;
}

/* The state machine: runs one state after another, until STATE_EXIT */
static void run_state_machine(struct simon_game *game)
{
    enum game_state state = STATE_IDLE;

    while(state != STATE_EXIT)
    {
        enum game_state next_state = STATE_EXIT;

        watchdog_beat(GAME);

        switch(state)
        {
            case STATE_IDLE:
                next_state = idle(game);
                break;
            case STATE_START_GAME:
                next_state = start_game(game);
                break;
            case STATE_SHOW_SEQUENCE:
                next_state = show_sequence(game);
                break;
            case STATE_WAIT_FOR_INPUT:
                next_state = wait_for_input(game);
                break;
            case STATE_CHECK_INPUT:
                next_state = check_input(game);
                break;
            case STATE_GAME_OVER:
                next_state = game_over(game);
                break;
            case STATE_EXIT:
                break;
        }

        /* Stopped in the middle of a game? Say so in that game's log */
        if(next_state == STATE_EXIT && state != STATE_IDLE)
        {
            if(stop_requested)
                print_and_log(LOG_INFO, "Game stopped before it ended");

            closelog();
            openlog("simon_says", LOG_PID, LOG_USER);
        }

        state = next_state;
    }
}

int run_game(void)
{
    struct gpiod_chip *chip = NULL;
    struct simon_game game = {0};
    int exit_code = EXIT_SUCCESS;

    if(start_watchdog_thread() < 0)
        return EXIT_FAILURE;

    if(initialize(&game.leds, &game.inputs, &chip, &game.buzzer) < 0)
    {
        print_and_log(LOG_ERR, "Game could not start");
        stop_watchdog_thread();
        cleanup(&game.leds, &game.inputs, chip, &game.buzzer);
        return EXIT_FAILURE;
    }

    wait_for_valid_clock();
    srand((int)time(NULL));

    run_state_machine(&game);  /* returns only after a stop request or an error */
    stop_watchdog_thread();

    if(stop_requested)
    {
        /* We are already stopping, so ignore another stop signal (Ctrl+C reaches us twice) */
        signal(SIGTERM, SIG_IGN);
        signal(SIGINT, SIG_IGN);

        print_and_log(LOG_INFO, "Stopped");
        stop_requested = 0;  /* otherwise the animation would end immediately */
        game_end_animation(&game.leds, &game.buzzer);
    }
    else
    {
        print_and_log(LOG_ERR, "The game ended because of an error");
        exit_code = EXIT_FAILURE;  /* the main process will start it again */
    }

    cleanup(&game.leds, &game.inputs, chip, &game.buzzer);
    return exit_code;
}
