/*
 * core/elements/resistor.c — резистор.
 *
 * Простейший двухвыводной линейный компонент. Служит образцом для
 * остальных компонентов палитры (этап 3).
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

static void resistor_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_calc_leads(e, 32);
    elm_set_bbox(e, 6);
}

static void resistor_stamp(CircuitElm *e, CircuitSim *sim)
{
    stamp_resistor(sim, e->nodes[0], e->nodes[1], e->params[0]);
}

static void resistor_do_step(CircuitElm *e, CircuitSim *sim)
{
    stamp_resistor(sim, e->nodes[0], e->nodes[1], e->params[0]);
}

static void resistor_calc_current(CircuitElm *e)
{
    e->current = (e->volts[0] - e->volts[1]) / e->params[0];
}

static void resistor_destroy(CircuitElm *e)
{
    free(e->params);
    free(e);
}

static void resistor_dump(CircuitElm *e, char *buf, size_t n)
{
    snprintf(buf, n, "r %d %d %d %d %d %.12g",
             e->x, e->y, e->x2, e->y2, e->flags, e->params[0]);
}

CircuitElm *resistor_create(int x, int y, int x2, int y2, double r)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_RESISTOR;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->paramCount = 1;
    e->params = (double *)malloc(sizeof(double));
    e->params[0] = (r <= 0) ? 1e-9 : r;

    e->setPoints = resistor_set_points;
    e->stamp = resistor_stamp;
    e->doStep = resistor_do_step;
    e->calculateCurrent = resistor_calc_current;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = resistor_dump;
    e->destroy = resistor_destroy;

    resistor_set_points(e);
    return e;
}
