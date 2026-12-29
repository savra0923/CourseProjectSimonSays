#include <string.h>
#include <unistd.h>

#include "inc/thread_manager.h"
#include "inc/logger.h"

static void *input_thread_main(void *argument);
static void *game_thread_main(void *argument);

static struct child_thread threads[THREAD_COUNT] = {
    [INPUT_THREAD] = {.name = "input thread", .function = input_thread_main},
    [GAME_THREAD]  = {.name = "game thread",  .function = game_thread_main}
};

/* ---- Cancellation handlers: run when a thread is cancelled, and also when it ends normally ---- */

static void input_thread_cleanup(void *argument)
{
    (void)argument;  /* the buttons stay open, the next input thread uses them */

    syslog(LOG_INFO, "Input thread ended");
    threads[INPUT_THREAD].has_ended = 1;
}

static void game_thread_cleanup(void *argument)
{
    struct simon_game *game = argument;

    turn_off_outputs(game);  /* do not leave a LED or the buzzer on */
    syslog(LOG_INFO, "Game thread ended");

    /* If it ended in the middle of a game, go back to the system log */
    closelog();
    openlog("simon_says", LOG_PID, LOG_USER);

    threads[GAME_THREAD].has_ended = 1;
}

/* ---- The threads ---- */

/* Input thread: watches the buttons and puts every press in the queue */
static void *input_thread_main(void *argument)
{
    struct simon_game *game = argument;
    struct button_press press;

    pthread_cleanup_push(input_thread_cleanup, game);
    syslog(LOG_INFO, "Input thread started");

    while(wait_for_button_press(&game->inputs, &press.color) == 0)
    {
        press.time_ms = current_time_ms();
        queue_push(&game->button_presses, press);

        /* so holding a button counts as one press */
        if(wait_for_button_release(&game->inputs, press.color) < 0)
            break;
    }

    /* We get here after a stop request or an error */
    pthread_cleanup_pop(1);  /* 1 = run the handler now */
    return NULL;
}

/* Game thread: runs the state machine */
static void *game_thread_main(void *argument)
{
    struct simon_game *game = argument;

    pthread_cleanup_push(game_thread_cleanup, game);
    syslog(LOG_INFO, "Game thread started");

    run_state_machine(game);

    /* We get here after a stop request or an error */
    pthread_cleanup_pop(1);  /* 1 = run the handler now */
    return NULL;
}

/* ---- Starting, watching and ending the threads ---- */

static int start_thread(enum watched id, struct simon_game *game)
{
    struct child_thread *child = &threads[id];

    child->has_ended = 0;
    watchdog_beat(id);  /* start counting from now */

    int result = pthread_create(&child->thread, NULL, child->function, game);
    if(result != 0)
    {
        print_and_log(LOG_ERR, "Failed to create the %s: %s", child->name, strerror(result));
        return -1;
    }

    child->is_running = 1;
    return 0;
}

/* Cancels the thread if it did not end by itself, and waits until it is gone.
   If even that gets stuck, the main process will notice and kill the game process */
static void end_thread(enum watched id)
{
    struct child_thread *child = &threads[id];

    if(!child->is_running)
        return;

    if(!child->has_ended)
    {
        print_and_log(LOG_WARNING, "Cancelling the %s", child->name);
        pthread_cancel(child->thread);
    }

    pthread_join(child->thread, NULL);
    child->is_running = 0;
}

/* Restarts the thread if it ended or is stuck */
static void check_thread(enum watched id, struct simon_game *game)
{
    struct child_thread *child = &threads[id];

    if(child->is_running && !child->has_ended)
    {
        if(!watchdog_is_stuck(id, THREAD_TIMEOUT_MS))
            return;  /* this thread is fine */

        print_and_log(LOG_ERR, "Watchdog: the %s is stuck", child->name);
    }

    end_thread(id);

    if(stop_requested)  /* it ended because we asked it to */
        return;

    print_and_log(LOG_ERR, "The %s is not running, restarting it", child->name);

    if(start_thread(id, game) == 0)
    {
        child->restart_count++;
        print_and_log(LOG_WARNING, "The %s was restarted (restart number %d)",
                      child->name, child->restart_count);
    }
}

void run_threads(struct simon_game *game)
{
    for(int id = 0; id < THREAD_COUNT; id++)
        (void)start_thread(id, game);  /* if this fails, check_thread tries again */

    while(!stop_requested)
    {
        watchdog_beat(GAME_PROCESS);

        for(int id = 0; id < THREAD_COUNT; id++)
            check_thread(id, game);

        sleep(1);  /* a stop signal ends the sleep early */
    }

    syslog(LOG_INFO, "Stop requested, waiting for the threads to end");
    queue_close(&game->button_presses);  /* wakes the game thread if it waits for a press */

    /* Give them time to end by themselves, then cancel whoever did not */
    for(int waited_ms = 0; waited_ms < THREAD_STOP_WAIT_MS; waited_ms += 50)
    {
        if(threads[INPUT_THREAD].has_ended && threads[GAME_THREAD].has_ended)
            break;

        usleep(50000);
    }

    for(int id = 0; id < THREAD_COUNT; id++)
        end_thread(id);
}
