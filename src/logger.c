#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "inc/logger.h"

void open_game_log(void)
{
    static char log_name[64];  /* static: syslog keeps using it after we return */
    time_t now = time(NULL);

    strftime(log_name, sizeof(log_name), "simon_says_%Y-%m-%d_%H-%M-%S", localtime(&now));
    openlog(log_name, LOG_PID, LOG_USER);
}

/* Tells scandir() which files to put in the list: only simon_says_*.log */
static int is_game_log(const struct dirent *file)
{
    size_t length = strlen(file->d_name);

    return strncmp(file->d_name, "simon_says_", 11) == 0 &&
           length > 4 && strcmp(file->d_name + length - 4, ".log") == 0;
}

void delete_old_logs(void)
{
    struct dirent **logs;
    char path[512];

    /* The names contain the date, so sorting by name puts the oldest first */
    int log_count = scandir(LOGS_FOLDER, &logs, is_game_log, alphasort);

    if(log_count < 0)
    {
        if(errno != ENOENT)  /* no folder yet = no logs yet, that is fine */
            print_and_log(LOG_ERR, "Failed to read %s: %s", LOGS_FOLDER, strerror(errno));
        return;
    }

    for(int i = 0; i < log_count; i++)
    {
        if(i <= log_count - MAX_GAME_LOGS)
        {
            snprintf(path, sizeof(path), "%s/%s", LOGS_FOLDER, logs[i]->d_name);
            if(unlink(path) < 0)
                print_and_log(LOG_ERR, "Failed to delete %s: %s", path, strerror(errno));
            else
                syslog(LOG_INFO, "Deleted old log %s", logs[i]->d_name);
        }

        free(logs[i]);
    }

    free(logs);
}

void print_and_log(int message_type, const char *format, ...)
{
    char message[MAX_MESSAGE_LENGTH];
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);

    if(message_type == LOG_ERR)
        fprintf(stderr, "%s\n", message);
    else
        printf("%s\n", message);

    syslog(message_type, "%s", message);
}
