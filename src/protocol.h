#ifndef TIME_SYNC_PROTOCOL_H
#define TIME_SYNC_PROTOCOL_H
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <time.h>

#define DEFAULT_PORT 5005
#define MAX_PACKET 1024

static inline double wall_time_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}
static inline void sleep_ms(double ms) {
    if (ms <= 0) return;
    struct timespec req;
    req.tv_sec = (time_t)(ms / 1000.0);
    req.tv_nsec = (long)((ms - (double)req.tv_sec * 1000.0) * 1e6);
    while (nanosleep(&req, &req) == -1) { }
}
#endif
