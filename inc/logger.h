#ifndef LOGGER_H
#define LOGGER_H

#include <syslog.h>  /* LOG_INFO, LOG_ERR */

#define MAX_MESSAGE_LENGTH 256

#define LOGS_FOLDER "/var/log/simon_says"  /* the same folder as in system/simon_says.conf */
#define MAX_GAME_LOGS 10

/* Connects to syslog with a name that includes the start time, for example
   simon_says_2026-12-26_16-30-05. rsyslog uses it as the log file's name. */
void open_game_log(void);

/* Deletes the oldest game logs, so that with the new one there are MAX_GAME_LOGS */
void delete_old_logs(void);

/* Prints a message to the screen and sends it to syslog.
   message_type: LOG_INFO or LOG_ERR. The rest works like printf.
   Do not end the text with \n, it is added automatically. */
void print_and_log(int message_type, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

#endif
