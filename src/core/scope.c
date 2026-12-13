/*
 * core/scope.c — реализация модели осциллографа.
 *
 * Точка пишется раз в интервал sampleDt = timeRange / viewPoints; внутри
 * интервала накапливаются min/max (как ScopePlot.timeStep в circuitjs1).
 * timeRange (диапазон захвата, с) и viewPoints (число точек по ширине
 * графика) задаёт UI; из них выводится шаг выборки.
 */
#include <stdlib.h>
#include <string.h>

#include "scope.h"

/* Шаг выборки: диапазон времени, делённый на число точек экрана. */
static double scope_dt(const Scope *s)
{
    if (s->timeRange > 0 && s->viewPoints > 0)
        return s->timeRange / s->viewPoints;
    double dt = (s->sim && s->sim->maxTimeStep > 0) ? s->sim->maxTimeStep : 5e-6;
    return dt * 64.0;   /* запасной вариант, если диапазон не задан */
}

/* Ёмкость буфера: степень двойки, покрывающая viewPoints. */
static int cap_for(int viewPoints)
{
    int cap = SCOPE_MIN_CAP;
    while (cap < viewPoints && cap < SCOPE_MAX_CAP)
        cap *= 2;
    return cap;
}

static void ch_alloc(ScopeChannel *ch, int cap)
{
    ch->minVal = (double *)malloc((size_t)cap * sizeof(double));
    ch->maxVal = (double *)malloc((size_t)cap * sizeof(double));
    ch->tval   = (double *)malloc((size_t)cap * sizeof(double));
    for (int i = 0; i < cap; i++) {
        ch->minVal[i] = 0;
        ch->maxVal[i] = 0;
        ch->tval[i] = 0;
    }
    ch->head = 0;
    ch->count = 0;
}

static void ch_free(ScopeChannel *ch)
{
    free(ch->minVal);
    free(ch->maxVal);
    free(ch->tval);
    ch->minVal = ch->maxVal = ch->tval = NULL;
}

Scope *scope_create(void)
{
    Scope *s = (Scope *)calloc(1, sizeof(Scope));
    if (!s)
        return NULL;
    s->cap = SCOPE_MIN_CAP;
    s->timeRange = 0.05;    /* 50 мс по умолчанию */
    s->viewPoints = SCOPE_MIN_CAP;
    s->unitsPerDiv = 5.0;
    s->lastSampleT = -1.0;
    return s;
}

/* Удвоить ёмкость буферов, сохранив порядок точек (старые -> новые). */
static void scope_grow(Scope *s)
{
    if (s->cap >= SCOPE_MAX_CAP)
        return;
    int oldcap = s->cap;
    int newcap = oldcap * 2;
    if (newcap > SCOPE_MAX_CAP)
        newcap = SCOPE_MAX_CAP;

    for (int c = 0; c < s->channelCount; c++) {
        ScopeChannel *ch = &s->ch[c];
        double *nmin = (double *)calloc((size_t)newcap, sizeof(double));
        double *nmax = (double *)calloc((size_t)newcap, sizeof(double));
        double *nt   = (double *)calloc((size_t)newcap, sizeof(double));
        if (!nmin || !nmax || !nt) {
            free(nmin); free(nmax); free(nt);
            return;
        }
        /* Переносим точки: старейшая — в индекс 0, свежая — в count-1. */
        for (int k = 0; k < ch->count; k++) {
            int src = (ch->head - k) & (oldcap - 1);
            int dst = (ch->count - 1) - k;
            nmin[dst] = ch->minVal[src];
            nmax[dst] = ch->maxVal[src];
            nt[dst]   = ch->tval[src];
        }
        free(ch->minVal); free(ch->maxVal); free(ch->tval);
        ch->minVal = nmin;
        ch->maxVal = nmax;
        ch->tval   = nt;
        ch->head   = ch->count - 1;   /* следующая запись — count */
    }
    s->cap = newcap;
}

/* Callback уведомления об удалении элемента. */
static void scope_on_elm_removed(void *user, CircuitElm *e)
{
    Scope *s = (Scope *)user;
    scope_detach_elm(s, e);
}

void scope_attach_sim(Scope *s, CircuitSim *sim)
{
    if (s->sim == sim)
        return;
    if (s->sim)
        sim_remove_elm_listener(s->sim, scope_on_elm_removed, s);
    s->sim = sim;
    if (sim)
        sim_add_elm_listener(sim, scope_on_elm_removed, s);
}

void scope_destroy(Scope *s)
{
    if (!s)
        return;
    if (s->sim)
        sim_remove_elm_listener(s->sim, scope_on_elm_removed, s);
    for (int i = 0; i < s->channelCount; i++)
        ch_free(&s->ch[i]);
    free(s);
}

int scope_add_channel(Scope *s, CircuitElm *elm, int signal)
{
    if (s->channelCount >= SCOPE_MAX_CHANNELS)
        return -1;
    int idx = s->channelCount++;
    ScopeChannel *ch = &s->ch[idx];
    memset(ch, 0, sizeof(*ch));
    ch->used = 1;
    ch->visible = 1;
    ch->elm = elm;
    ch->signal = signal;
    ch_alloc(ch, s->cap);
    return idx;
}

void scope_remove_channel(Scope *s, int index)
{
    if (index < 0 || index >= s->channelCount)
        return;
    ch_free(&s->ch[index]);
    for (int i = index; i < s->channelCount - 1; i++)
        s->ch[i] = s->ch[i + 1];
    s->channelCount--;
}

void scope_detach_elm(Scope *s, CircuitElm *elm)
{
    for (int i = s->channelCount - 1; i >= 0; i--) {
        if (elm == NULL || s->ch[i].elm == elm)
            scope_remove_channel(s, i);
    }
}

double scope_channel_value(const ScopeChannel *ch)
{
    if (!ch->used || !ch->elm)
        return 0.0;
    if (ch->signal == SCOPE_CURRENT)
        return ch->elm->current;
    /* Напряжение — разность потенциалов выводов. */
    return ch->elm->volts[0] - ch->elm->volts[1];
}

void scope_sample(Scope *s)
{
    double t = s->sim ? s->sim->t : 0.0;
    double dt = scope_dt(s);

    int newPoint = 0;
    if (s->lastSampleT < 0 || t - s->lastSampleT >= dt) {
        newPoint = 1;
        /* Шаг вперёд по сетке времени, чтобы не «дрожать» при равном t. */
        if (s->lastSampleT < 0)
            s->lastSampleT = t;
        else
            s->lastSampleT += dt;
    }

    /* Буфер полон — расширяем (как scopePointCount растёт с шириной окна). */
    if (newPoint && s->channelCount > 0 && s->ch[0].count >= s->cap)
        scope_grow(s);

    for (int i = 0; i < s->channelCount; i++) {
        ScopeChannel *ch = &s->ch[i];
        double v = scope_channel_value(ch);

        if (newPoint) {
            ch->head = (ch->head + 1) & (s->cap - 1);
            ch->minVal[ch->head] = v;
            ch->maxVal[ch->head] = v;
            ch->tval[ch->head] = t;
            if (ch->count < s->cap)
                ch->count++;
        } else if (ch->count > 0) {
            /* Накопить min/max внутри текущего интервала. */
            if (v < ch->minVal[ch->head]) ch->minVal[ch->head] = v;
            if (v > ch->maxVal[ch->head]) ch->maxVal[ch->head] = v;
        }
    }
}

void scope_set_time_range(Scope *s, double seconds)
{
    if (seconds <= 0)
        return;
    s->timeRange = seconds;
    scope_clear(s);
}

double scope_time_range(const Scope *s)
{
    return s->timeRange;
}

void scope_set_view_points(Scope *s, int points)
{
    if (points < 1)
        return;
    int newcap = cap_for(points);
    s->viewPoints = points;
    /* Если точек стало больше, чем ёмкость — расширяем буферы. */
    if (newcap > s->cap) {
        while (s->cap < newcap && s->cap < SCOPE_MAX_CAP)
            scope_grow(s);
    }
}

void scope_set_units_per_div(Scope *s, double upDiv)
{
    if (upDiv <= 0)
        return;
    s->unitsPerDiv = upDiv;
}

double scope_units_per_div(const Scope *s)
{
    return s->unitsPerDiv;
}

void scope_set_channel_visible(Scope *s, int idx, int visible)
{
    if (idx < 0 || idx >= s->channelCount)
        return;
    s->ch[idx].visible = visible ? 1 : 0;
}

int scope_channel_visible(const Scope *s, int idx)
{
    if (idx < 0 || idx >= s->channelCount)
        return 0;
    return s->ch[idx].visible;
}

int scope_point_count(const Scope *s, int idx)
{
    if (idx < 0 || idx >= s->channelCount)
        return 0;
    return s->ch[idx].count;
}

void scope_point(const Scope *s, int idx, int back,
                 double *t, double *min, double *max)
{
    double zt = 0, zmin = 0, zmax = 0;
    if (idx >= 0 && idx < s->channelCount) {
        const ScopeChannel *ch = &s->ch[idx];
        if (back >= 0 && back < ch->count) {
            int pos = (ch->head - back) & (s->cap - 1);
            zt = ch->tval[pos];
            zmin = ch->minVal[pos];
            zmax = ch->maxVal[pos];
        }
    }
    if (t) *t = zt;
    if (min) *min = zmin;
    if (max) *max = zmax;
}

void scope_range(const Scope *s, int idx, int n, double *min, double *max)
{
    *min = 1e30;
    *max = -1e30;
    if (idx < 0 || idx >= s->channelCount)
        return;
    const ScopeChannel *ch = &s->ch[idx];
    if (n > ch->count)
        n = ch->count;
    for (int k = 0; k < n; k++) {
        double lo, hi;
        scope_point(s, idx, k, NULL, &lo, &hi);
        if (lo < *min) *min = lo;
        if (hi > *max) *max = hi;
    }
    if (*min > *max) {
        *min = -1.0;
        *max = 1.0;
    }
}

void scope_clear(Scope *s)
{
    for (int i = 0; i < s->channelCount; i++) {
        s->ch[i].head = 0;
        s->ch[i].count = 0;
    }
    s->lastSampleT = -1.0;
}
