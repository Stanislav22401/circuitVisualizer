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

static void switch_draw(CircuitElm *e, Gfx *g)
{
    int closed = (e->flags & 1) == 0;
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));
    /* Первый ус. */
    gfx_draw_thick_line(g, e->point1.x, e->point1.y, e->lead1.x, e->lead1.y);
    /* Второй ус. */
    gfx_draw_thick_line(g, e->lead2.x, e->lead2.y, e->point2.x, e->point2.y);

    if (closed) {
        /* Замкнут: линия между усами. */
        gfx_draw_thick_line(g, e->lead1.x, e->lead1.y, e->lead2.x, e->lead2.y);
    } else {
        /* Разомкнут: наклонный рычаг. */
        double len = e->dn;
        if (len < 1) len = 1;
        double px = -e->dy / len, py = e->dx / len;
        int ex = (int)(e->lead1.x + (e->lead2.x - e->lead1.x) * 0.6 + px * 10);
        int ey = (int)(e->lead1.y + (e->lead2.y - e->lead1.y) * 0.6 + py * 10);
        gfx_draw_thick_line(g, e->lead1.x, e->lead1.y, ex, ey);
        gfx_draw_thick_line(g, e->lead2.x, e->lead2.y, e->lead2.x, e->lead2.y);
    }

    /* Точки тока рисуем только у замкнутого выключателя: разомкнутый ток
     * не проводит (как doDots под условием position == 0 в circuitjs1). */
    if (closed)
        elm_draw_dots(g, e->point1, e->point2, e->curcount);

    elm_draw_posts(e, g);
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
    /* Разомкнутый выключатель не проводит ток (как calculateCurrent в
     * circuitjs1: при position == 1 current = 0). */
    if (e->flags & 1)
        e->current = 0;
    else
        e->current = (e->volts[0] - e->volts[1]) / SW_CLOSED_R;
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
    e->draw = switch_draw;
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
