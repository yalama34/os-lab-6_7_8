#include <stdint.h>
#include <stdbool.h>

#include "timer.h"
#include "os_api.h"

void timer_init(timer *t) {
    t->running = false;
    t->started_at = 0;
    t->elapsed = 0;
}

void timer_start(timer *t) {
    if (t->running) {
        return;
    }
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX){
        return;
    }

    t->running = true;
    t->started_at = now;
} 

void timer_stop(timer *t) {
    if (!t->running) {
        return;
    }
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX){
        return;
    }

    t->running = false;
    t->elapsed += now - t->started_at;
}

uint64_t timer_time(const timer *t) {
    if (!t->running){
        return t->elapsed;
    }

    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX){
        return UINT64_MAX;
    }

    return t->elapsed + (now - t->started_at);
}