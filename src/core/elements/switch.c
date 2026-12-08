/*
 * core/elements/switch.c — выключатель (SPST).
 *
 * Модель MVP: резистор с малым сопротивлением (замкнут) или большим
 * (разомкнут). Переключение состояния — через elm_switch_toggle.
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

#define SW_CLOSED_R 1e-3
#define SW_OPEN_R   1e9

static void switch_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_calc_leads(e, 32);
    elm_set_bbox(e, 16);
}

static double switch_resistance(CircuitElm *e)
{
    return (e->flags & 1) ? SW_OPEN_R : SW_CLOSED_R;
}

static void switch_stamp(CircuitElm *e, CircuitSim *sim)
{
    stamp_resistor(sim, e->nodes[0], e->nodes[1], switch_resistance(e));
}

static void switch_calc_current(CircuitElm *e)
{
    e->current = (e->volts[0] - e->volts[1]) / switch_resistance(e);
}

static void switch_destroy(CircuitElm *e)
{
    free(e->params);
    free(e);
}

static void switch_dump(CircuitElm *e, char *buf, size_t n)
{
    snprintf(buf, n, "s %d %d %d %d %d %d",
             e->x, e->y, e->x2, e->y2, e->flags,
             (e->flags & 1) ? 1 : 0);
}

CircuitElm *switch_create(int x, int y, int x2, int y2, int open)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_SWITCH;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->flags = open ? 1 : 0;    /* бит 0: 1 — разомкнут */
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->setPoints = switch_set_points;
    e->stamp = switch_stamp;
    e->calculateCurrent = switch_calc_current;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = switch_dump;
    e->destroy = switch_destroy;

    switch_set_points(e);
    return e;
}

/* Переключить состояние (замкнут <-> разомкнут). */
void elm_switch_toggle(CircuitElm *e)
{
    e->flags ^= 1;
}

int elm_switch_is_closed(CircuitElm *e)
{
    return (e->flags & 1) == 0;
}
