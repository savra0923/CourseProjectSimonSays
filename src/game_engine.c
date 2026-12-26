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

volatile sig_atomic_t stop_requested = 0;

/* What the game is doing right now */
enum game_state {
    STATE_IDLE,            /* waiting for a player */
    STATE_START_GAME,      /* new log file and start animation */
    STATE_SHOW_SEQUENCE,   /* add one color and show the whole sequence */
    STATE_WAIT_FOR_INPUT,  /* waiting for the player to press a button */
    STATE_CHECK_INPUT,     /* was it the right button? */
    STATE_GAME_OVER,       /* animation, score and statistics */
    STATE_EXIT             /* stop request or error: leave the program */
};

/* Everything the states need to share */
struct simon_game {
    struct led_manager leds;
    struct input_manager inputs;
    struct pwm_buzzer buzzer;
    struct run_stats run;   /* statistics of the current game */
    int player_index;       /* which color of the sequence the player must press now */
    enum led_id pressed;    /* the last button pressed */
    long reaction_ms;       /* how long that press took */
};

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

/* ---- The states. Each function does its job and returns the next state ---- */

static enum game_state idle(struct simon_game *game)
{
    print_and_log(LOG_INFO, "Press any button to start");

    if(wait_for_button_press(&game->inputs, &game->pressed, WAIT_FOREVER) < 0)
        return STATE_EXIT;

    if(wait_for_button_release(&game->inputs, game->pressed) < 0)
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
        if(light_led(&game->leds, sequence[i], &game->buzzer, 500) < 0)
            return STATE_EXIT;

        usleep(250000); /* Gap between colors */
    }

    game->player_index = 0;
    return STATE_WAIT_FOR_INPUT;
}

static enum game_state wait_for_input(struct simon_game *game)
{
    long wait_started_ms = current_time_ms();
    int wait_result = wait_for_button_press(&game->inputs, &game->pressed, RESPONSE_TIMEOUT_MS);

    if(wait_result < 0)
        return STATE_EXIT;

    if(wait_result == BUTTON_TIMEOUT)
    {
        print_and_log(LOG_INFO, "Too slow! Game over.");
        game->run.end_reason = "timeout";
        return STATE_GAME_OVER;
    }

    game->reaction_ms = current_time_ms() - wait_started_ms;
    syslog(LOG_INFO, "%s button pressed after %ld ms", led_name(game->pressed), game->reaction_ms);
    return STATE_CHECK_INPUT;
}

static enum game_state check_input(struct simon_game *game)
{
    /* Show the pressed color, right or wrong */
    if(light_led(&game->leds, game->pressed, &game->buzzer, 0) < 0)
        return STATE_EXIT;

    if(game->pressed != sequence[game->player_index])
    {
        usleep(250000);  /* a short gap before the game over animation */
        print_and_log(LOG_INFO, "Wrong answer! Game over.");
        game->run.end_reason = "wrong button";
        return STATE_GAME_OVER;
    }

    add_reaction_time(&game->run, game->reaction_ms);
    game->player_index++;

    if(wait_for_button_release(&game->inputs, game->pressed) < 0)
        return STATE_EXIT;

    usleep(250000);

    if(game->player_index == sequence_length)
        return STATE_SHOW_SEQUENCE;   /* finished this level */

    return STATE_WAIT_FOR_INPUT;      /* more colors to press */
}

static enum game_state game_over(struct simon_game *game)
{
    if(game_end_animation(&game->leds, &game->buzzer) < 0)
        return STATE_EXIT;

    /* so a held button does not start the next game */
    if(wait_for_button_release(&game->inputs, game->pressed) < 0)
        return STATE_EXIT;

    game->run.score = sequence_length - 1;
    print_and_log(LOG_INFO, "Game over: reason=%s, final score=%d, average reaction=%ld ms, fastest=%ld ms",
                  game->run.end_reason, game->run.score,
                  average_reaction_ms(&game->run), game->run.fastest_reaction_ms);
    save_stats(&game->run);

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

int main(void)
{
    struct gpiod_chip *chip = NULL;
    struct simon_game game = {0};
    struct sigaction stop_action = {0};
    int exit_code = EXIT_SUCCESS;

    /* Messages between games go to the system log, not to a game's log */
    openlog("simon_says", LOG_PID, LOG_USER);

    stop_action.sa_handler = handle_stop_signal;
    sigaction(SIGTERM, &stop_action, NULL);
    sigaction(SIGINT, &stop_action, NULL);

    if(initialize(&game.leds, &game.inputs, &chip, &game.buzzer) < 0)
    {
        print_and_log(LOG_ERR, "Game could not start");
        cleanup(&game.leds, &game.inputs, chip, &game.buzzer);
        closelog();
        return EXIT_FAILURE;
    }

    wait_for_valid_clock();
    srand((int)time(NULL));

    run_state_machine(&game);

    /* We only get here after a stop request or an error */
    if(stop_requested)
    {
        print_and_log(LOG_INFO, "Stopped");
        stop_requested = 0;  /* otherwise the animation would end immediately */
        game_end_animation(&game.leds, &game.buzzer);
    }
    else
    {
        print_and_log(LOG_ERR, "Game stopped because of an error");
        exit_code = EXIT_FAILURE;
    }

    cleanup(&game.leds, &game.inputs, chip, &game.buzzer);
    closelog();
    return exit_code;
}
