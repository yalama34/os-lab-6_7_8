#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include <stdbool.h>

typedef struct timer{
    bool running;
    uint64_t started_at;
    uint64_t elapsed;
} timer;

void timer_init(timer *t);
void timer_start(timer *t);
void timer_stop(timer *t);
uint64_t timer_time(const timer *t);

#endif