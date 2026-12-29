/* The main process. It does not play: it starts the game in a child process,
   watches it, and starts it again if it crashes or gets stuck.
   monit watches this process. */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "inc/game_engine.h"
#include "inc/watchdog.h"
#include "inc/logger.h"

#define ALIVE_FILE "/var/run/game_engine.alive"  /* the same file as in system/monitrc */
#define PROCESS_STOP_WAIT_MS 10000   /* after SIGTERM, wait this long before SIGKILL */
#define PROCESS_CHECK_MS 200
#define SECONDS_BEFORE_RESTART 2

atomic_int stop_requested = 0;

/* Runs when we receive SIGTERM (init.d stop) or SIGINT (Ctrl+C).
   The child process inherits it from fork() */
static void handle_stop_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

/* "The main process is alive": updates the time of a file that monit checks */
static void tell_monit_we_are_alive(void)
{
    int file = open(ALIVE_FILE, O_WRONLY | O_CREAT, 0644);

    if(file < 0)
        return;  /* monit will notice that the file is old */

    futimens(file, NULL);  /* NULL = now */
    close(file);
}

/* Returns the child's PID, or -1 on an error */
static pid_t start_game_process(void)
{
    watchdog_beat(GAME_PROCESS);  /* start counting from now */
    fflush(stdout);               /* otherwise the child may print our text again */

    pid_t pid = fork();

    if(pid < 0)
    {
        print_and_log(LOG_ERR, "Failed to create the game process: %s", strerror(errno));
        return -1;
    }

    if(pid == 0)
    {
        /* If the main process dies, the kernel sends us SIGTERM, so we do not stay alone */
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        exit(run_game());
    }

    syslog(LOG_INFO, "Game process started (PID %d)", (int)pid);
    return pid;
}

/* Reaps the child if it ended, so it does not stay a zombie.
   Returns 1 if it is gone, 0 if it is still running */
static int reap_game_process(pid_t pid)
{
    int status;

    tell_monit_we_are_alive();  /* we get here several times a second */

    pid_t result = waitpid(pid, &status, WNOHANG);

    if(result == 0 || (result < 0 && errno == EINTR))
        return 0;

    if(result < 0)
        print_and_log(LOG_ERR, "waitpid failed: %s", strerror(errno));
    else if(WIFSIGNALED(status))
        print_and_log(LOG_ERR, "The game process was killed by signal %d (%s)",
                      WTERMSIG(status), strsignal(WTERMSIG(status)));
    else
        syslog(LOG_INFO, "The game process ended with exit code %d", WEXITSTATUS(status));

    return 1;
}

/* Asks the child to end. If it does not, kills it */
static void end_game_process(pid_t pid)
{
    kill(pid, SIGTERM);

    for(int waited_ms = 0; waited_ms < PROCESS_STOP_WAIT_MS; waited_ms += PROCESS_CHECK_MS)
    {
        if(reap_game_process(pid))
            return;

        usleep(PROCESS_CHECK_MS * 1000);
    }

    print_and_log(LOG_ERR, "The game process does not respond, killing it");
    kill(pid, SIGKILL);

    while(!reap_game_process(pid))
        usleep(PROCESS_CHECK_MS * 1000);
}

/* Returns when the child is gone: it ended, crashed, got stuck, or we were asked to stop */
static void watch_game_process(pid_t pid)
{
    while(!reap_game_process(pid))
    {
        if(stop_requested)
        {
            end_game_process(pid);
            return;
        }

        if(watchdog_is_stuck(GAME_PROCESS, PROCESS_TIMEOUT_MS))
        {
            print_and_log(LOG_ERR, "Watchdog: the game process is stuck");
            end_game_process(pid);
            return;
        }

        usleep(PROCESS_CHECK_MS * 1000);
    }
}

int main(void)
{
    struct sigaction stop_action = {0};

    /* Messages between games go to the system log, not to a game's log */
    openlog("simon_says", LOG_PID, LOG_USER);
    syslog(LOG_INFO, "Program started");

    stop_action.sa_handler = handle_stop_signal;
    if(sigaction(SIGTERM, &stop_action, NULL) < 0 || sigaction(SIGINT, &stop_action, NULL) < 0)
        print_and_log(LOG_ERR, "Failed to set the stop signals: %s", strerror(errno));

    if(watchdog_init() < 0)
    {
        closelog();
        return EXIT_FAILURE;
    }

    while(!stop_requested)
    {
        pid_t pid = start_game_process();

        if(pid > 0)
            watch_game_process(pid);

        if(!stop_requested)
        {
            print_and_log(LOG_ERR, "The game process is not running, restarting it");
            sleep(SECONDS_BEFORE_RESTART);
        }
    }

    syslog(LOG_INFO, "Program ended");
    closelog();
    return EXIT_SUCCESS;
}
