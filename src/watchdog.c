#include <errno.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/mman.h>

#include "inc/watchdog.h"
#include "inc/input_manager.h"
#include "inc/logger.h"

/* When each one last said "I am alive" */
static atomic_long *last_beat_ms = NULL;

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
