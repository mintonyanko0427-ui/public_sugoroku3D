#ifndef SUGOROKU_LAUNCH_H
#define SUGOROKU_LAUNCH_H
#include <stdlib.h>
#include <stdbool.h>
enum { DEFAULT_PORT = 5252 };
static inline int number(const char *text, int min, int max) {
    char *end;
    long n = strtol(text, &end, 10);
    return *text && !*end && n >= min && n <= max ? (int)n : -1;
}

int run_window(bool online, const char *address, int players, int port, bool local_only);
#endif
