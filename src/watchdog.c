#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "inc/watchdog.h"
#include "inc/input_manager.h"
#include "inc/logger.h"

/* When each one last said "I am alive" */
static atomic_long *last_beat_ms = NULL;

static pthread_t watchdog_thread;

/* Called before fork(), so both processes see the same memory */
int watchdog_init(void)
{
    last_beat_ms = mmap(NULL, WATCHED_COUNT * sizeof(*last_beat_ms), PROT_READ | PROT_WRITE,
                        MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    if(last_beat_ms == MAP_FAILED)
    {
        print_and_log(LOG_ERR, "Failed to create the watchdog memory: %s", strerror(errno));
        return -1;
    }

    return 0;
}

/* "I am alive" */
void watchdog_beat(enum watched who)
{
    last_beat_ms[who] = current_time_ms();
}

/* Returns 1 if there was no beat for more than timeout_ms */
int watchdog_is_stuck(enum watched who, long timeout_ms)
{
    return current_time_ms() - last_beat_ms[who] > timeout_ms;
}

/* Cancellation handler: runs when the watchdog thread is cancelled */
static void watchdog_thread_cleanup(void *argument)
{
    (void)argument;
    syslog(LOG_INFO, "Watchdog thread ended");
}

/* Once a second, checks that the game is not stuck */
static void *watchdog_thread_main(void *argument)
{
    (void)argument;

    pthread_cleanup_push(watchdog_thread_cleanup, NULL);
    syslog(LOG_INFO, "Watchdog thread started");

    while(1)
    {
        watchdog_beat(WATCHDOG_THREAD);

        if(watchdog_is_stuck(GAME, GAME_TIMEOUT_MS))
        {
            print_and_log(LOG_ERR, "Watchdog: the game is stuck, ending the game process");
            _exit(EXIT_FAILURE);  /* ends the whole process now. The main process restarts it */
        }

        sleep(1);  /* pthread_cancel() takes effect here */
    }

    pthread_cleanup_pop(0);  /* never reached, but every push needs a pop */
    return NULL;
}

int start_watchdog_thread(void)
{
    watchdog_beat(GAME);  /* start counting from now */

    int result = pthread_create(&watchdog_thread, NULL, watchdog_thread_main, NULL);
    if(result != 0)
    {
        print_and_log(LOG_ERR, "Failed to create the watchdog thread: %s", strerror(result));
        return -1;
    }

    return 0;
}

void stop_watchdog_thread(void)
{
    pthread_cancel(watchdog_thread);
    pthread_join(watchdog_thread, NULL);
}
