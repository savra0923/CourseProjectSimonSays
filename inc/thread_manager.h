#ifndef THREAD_MANAGER_H
#define THREAD_MANAGER_H

#include <pthread.h>
#include <stdatomic.h>

#include "game_engine.h"
#include "watchdog.h"

#define THREAD_COUNT 2              /* INPUT_THREAD and GAME_THREAD */
#define THREAD_STOP_WAIT_MS 3000    /* after a stop request, wait this long before cancelling */

struct child_thread {
    const char *name;
    void *(*function)(void *);  /* the function the thread runs */
    pthread_t thread;
    int is_running;             /* 1 = created, and not joined yet */
    atomic_int has_ended;       /* the thread sets this to 1 when it ends */
    int restart_count;
};

/* Runs the child threads. Returns only after a stop request */
void run_threads(struct simon_game *game);

#endif
