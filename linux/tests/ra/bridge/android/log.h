/* For ra_client.c on a computer. */
#include <stdio.h>
#define ANDROID_LOG_INFO 0
#define ANDROID_LOG_ERROR 0
#define __android_log_print(level, tag, ...) ((void)(level), printf("log: " __VA_ARGS__), putchar('\n'), fflush(stdout))
