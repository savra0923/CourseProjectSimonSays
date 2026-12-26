#ifndef BUTTON_QUEUE_H
#define BUTTON_QUEUE_H

#include <pthread.h>

#include "simon_says.h"

#define QUEUE_SIZE 16
#define QUEUE_TIMEOUT 1

/* One press: which button, and when (from current_time_ms) */
struct button_press {
    enum led_id color;
    long time_ms;
};

/* Button presses waiting for the game thread, oldest first */
struct button_queue {
    struct button_press presses[QUEUE_SIZE];  /* the waiting presses */
    int oldest_index;              /* where the oldest press is stored */
    int waiting_count;             /* how many presses are waiting */
    int is_closed;                 /* 1 = no more presses will come */
    pthread_mutex_t mutex;         /* protects all the fields above */
    pthread_cond_t queue_changed;  /* wakes the game thread */
};

int queue_init(struct button_queue *queue);
void queue_push(struct button_queue *queue, struct button_press press);
int queue_pop(struct button_queue *queue, struct button_press *press, int timeout_ms);
void queue_clear(struct button_queue *queue);
void queue_close(struct button_queue *queue);
void queue_destroy(struct button_queue *queue);

#endif
