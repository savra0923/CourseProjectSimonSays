#include <stdarg.h>
#include <stdio.h>

#include "inc/logger.h"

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
