#ifndef LOGGER_H
#define LOGGER_H

#include <syslog.h>  /* LOG_INFO, LOG_ERR */

#define MAX_MESSAGE_LENGTH 256

/* Prints a message to the screen and sends it to syslog.
   message_type: LOG_INFO or LOG_ERR. The rest works like printf.
   Do not end the text with \n, it is added automatically. */
void print_and_log(int message_type, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

#endif
