/*
 * core/scope.c — реализация модели осциллографа.
 */
#include <stdlib.h>
#include <string.h>

#include "scope.h"

Scope *scope_create(void)
{
    return (Scope *)calloc(1, sizeof(Scope));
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
    /* Отписываемся от прежнего симулятора. */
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
    ch->elm = elm;
    ch->signal = signal;
    return idx;
}

void scope_remove_channel(Scope *s, int index)
{
    if (index < 0 || index >= s->channelCount)
        return;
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
    for (int i = 0; i < s->channelCount; i++) {
        ScopeChannel *ch = &s->ch[i];
        double v = scope_channel_value(ch);
        ch->buf[ch->head] = v;
        ch->head = (ch->head + 1) & (SCOPE_BUF_SIZE - 1);
        if (ch->count < SCOPE_BUF_SIZE)
            ch->count++;
    }
    s->sampleCount++;
}

double scope_get(const Scope *s, int idx, int back)
{
    if (idx < 0 || idx >= s->channelCount)
        return 0.0;
    const ScopeChannel *ch = &s->ch[idx];
    if (back < 0 || back >= ch->count)
        return 0.0;
    /* back=0 — самая свежая запись (head-1). */
    int pos = (ch->head - 1 - back) & (SCOPE_BUF_SIZE - 1);
    return ch->buf[pos];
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
        double v = scope_get(s, idx, k);
        if (v < *min) *min = v;
        if (v > *max) *max = v;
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
    s->sampleCount = 0;
}
