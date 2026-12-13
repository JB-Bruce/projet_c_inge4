#include "timer.h"

#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

// horloge monotone : ne bouge pas si on change l heure du pc
double time_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

void sleep_ms(double ms)
{
    if (ms <= 0)
        return;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000.0);
    ts.tv_nsec = (long)((ms - ts.tv_sec * 1000.0) * 1000000.0);
    nanosleep(&ts, NULL);
#endif
}

void stats_init(Stats *s, double budget_ms)
{
    s->total_ms = 0;
    s->worst_ms = 0;
    s->best_ms = 1e9;
    s->budget_ms = budget_ms;
    s->count = 0;
    s->missed = 0;
}

void stats_add(Stats *s, double ms)
{
    s->total_ms += ms;
    s->count++;
    if (ms > s->worst_ms) s->worst_ms = ms;
    if (ms < s->best_ms)  s->best_ms = ms;
    if (ms > s->budget_ms) s->missed++;
}

void stats_print(const Stats *s, FILE *out)
{
    if (s->count == 0)
        return;
    double avg = s->total_ms / s->count;
    fprintf(out, "\n=== Temps par generation (%d generations) ===\n", s->count);
    fprintf(out, "Moyenne   : %.4f ms\n", avg);
    fprintf(out, "Meilleur  : %.4f ms\n", s->best_ms);
    fprintf(out, "Pire      : %.4f ms\n", s->worst_ms);
    fprintf(out, "Jitter    : %.4f ms (pire - moyenne)\n", s->worst_ms - avg);
    fprintf(out, "Budget    : %.4f ms -> depasse %d fois\n", s->budget_ms, s->missed);
}
