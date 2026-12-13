#ifndef TIMER_H
#define TIMER_H

#include <stdio.h>

typedef struct {
    double total_ms;
    double worst_ms;
    double best_ms;
    double budget_ms;   // 1000 / target_hz
    int count;
    int missed;         // nb de generations au dessus du budget
} Stats;

double time_now_ms(void);
void sleep_ms(double ms);

void stats_init(Stats *s, double budget_ms);
void stats_add(Stats *s, double ms);
void stats_print(const Stats *s, FILE *out);

#endif
