#include <errno.h>
#include <time.h>

#include "inc/button_queue.h"
#include "inc/led_manager.h"
#include "inc/logger.h"

int queue_init(struct button_queue *queue)
{
    pthread_condattr_t attributes;

    queue->oldest_index = 0;
    queue->waiting_count = 0;
    queue->is_closed = 0;

    if(pthread_mutex_init(&queue->mutex, NULL) != 0)
        return -1;

    /* Timeouts use CLOCK_MONOTONIC, so NTP changing the clock cannot break them */
    pthread_condattr_init(&attributes);
    pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
    int result = pthread_cond_init(&queue->queue_changed, &attributes);
    pthread_condattr_destroy(&attributes);

    if(result != 0)
    {
        pthread_mutex_destroy(&queue->mutex);
        return -1;
    }

    return 0;
}

/* Called by the input thread: add one press */
void queue_push(struct button_queue *queue, struct button_press press)
{
    int is_full;

    pthread_mutex_lock(&queue->mutex);

    is_full = (queue->waiting_count == QUEUE_SIZE);
    if(!is_full)
    {
        int free_index = (queue->oldest_index + queue->waiting_count) % QUEUE_SIZE;

        queue->presses[free_index] = press;
        queue->waiting_count++;
        pthread_cond_signal(&queue->queue_changed);
    }

    pthread_mutex_unlock(&queue->mutex);

    if(is_full)
        syslog(LOG_WARNING, "The queue is full, a %s press was dropped", led_name(press.color));
}

/* Cancellation handler of queue_pop */
static void unlock_mutex(void *mutex)
{
    pthread_mutex_unlock(mutex);
}

/* Called by the game thread: take the oldest press, sleeping until there is one.
   Returns 0 on success, QUEUE_TIMEOUT if no press came in time, -1 if the queue is closed. */
int queue_pop(struct button_queue *queue, struct button_press *press, int timeout_ms)
{
    struct timespec deadline;
    int wait_result = 0;
    int result = -1;

    /* The moment to give up: now + timeout_ms */
    clock_gettime(CLOCK_MONOTONIC, &deadline);
    deadline.tv_sec += timeout_ms / 1000;
    deadline.tv_nsec += (timeout_ms % 1000) * 1000000L;
    if(deadline.tv_nsec >= 1000000000L)
    {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&queue->mutex);

    /* If we are cancelled while waiting, we hold the mutex and must unlock it */
    pthread_cleanup_push(unlock_mutex, &queue->mutex);

    while(queue->waiting_count == 0 && !queue->is_closed && wait_result != ETIMEDOUT)
        wait_result = pthread_cond_timedwait(&queue->queue_changed, &queue->mutex, &deadline);

    if(queue->is_closed)
        result = -1;
    else if(queue->waiting_count == 0)
        result = QUEUE_TIMEOUT;
    else
    {
        *press = queue->presses[queue->oldest_index];
        queue->oldest_index = (queue->oldest_index + 1) % QUEUE_SIZE;
        queue->waiting_count--;
        result = 0;
    }

    pthread_cleanup_pop(1);  /* 1 = run the handler now, which unlocks the mutex */
    return result;
}

/* Forget every waiting press */
void queue_clear(struct button_queue *queue)
{
    int ignored_count;

    pthread_mutex_lock(&queue->mutex);
    ignored_count = queue->waiting_count;
    queue->waiting_count = 0;
    pthread_mutex_unlock(&queue->mutex);

    if(ignored_count > 0)
        syslog(LOG_INFO, "Ignored %d presses made too early", ignored_count);
}

/* Announce that no more presses will come */
void queue_close(struct button_queue *queue)
{
    pthread_mutex_lock(&queue->mutex);
    queue->is_closed = 1;
    pthread_cond_signal(&queue->queue_changed);
    pthread_mutex_unlock(&queue->mutex);
}

void queue_destroy(struct button_queue *queue)
{
    pthread_cond_destroy(&queue->queue_changed);
    pthread_mutex_destroy(&queue->mutex);
}
