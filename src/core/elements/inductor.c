/*
 * core/elements/inductor.c — катушка индуктивности.
 *
 * Компаньон-модель (Нортон), как в Inductor.java:
 *   - трапециевидное интегрирование (по умолчанию): R = 2L/dt;
 *   - обратный Эйлер (FLAG_BACK_EULER):            R = L/dt.
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

#define LF_INDUCTANCE 0
#define LF_INITIALI   1

#define FLAG_BACK_EULER 2

typedef struct IndState {
    double compResistance;
    double current;         /* ток через катушку (состояние) */
    double curSourceValue;
} IndState;

static void ind_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_calc_leads(e, 32);
    elm_set_bbox(e, 8);
}

static int ind_is_trapezoidal(CircuitElm *e)
{
    return (e->flags & FLAG_BACK_EULER) == 0;
}

static void ind_stamp(CircuitElm *e, CircuitSim *sim)
{
    IndState *st = (IndState *)e->state;
    double l = e->params[LF_INDUCTANCE];
    if (ind_is_trapezoidal(e))
        st->compResistance = 2 * l / sim->timeStep;
    else
        st->compResistance = l / sim->timeStep;

    stamp_resistor(sim, e->nodes[0], e->nodes[1], st->compResistance);
    stamp_right_side(sim, e->nodes[0], 0);
    stamp_right_side(sim, e->nodes[1], 0);
}

static void ind_start_iteration(CircuitElm *e, CircuitSim *sim)
{
    (void)sim;
    IndState *st = (IndState *)e->state;
    double voltdiff = e->volts[0] - e->volts[1];
    if (ind_is_trapezoidal(e))
        st->curSourceValue = voltdiff / st->compResistance + st->current;
    else
        st->curSourceValue = st->current;
}

static void ind_do_step(CircuitElm *e, CircuitSim *sim)
{
    IndState *st = (IndState *)e->state;
    stamp_current_source(sim, e->nodes[0], e->nodes[1], st->curSourceValue);
}

static void ind_calc_current(CircuitElm *e)
{
    IndState *st = (IndState *)e->state;
    double voltdiff = e->volts[0] - e->volts[1];
    if (st->compResistance > 0)
        st->current = voltdiff / st->compResistance + st->curSourceValue;
    e->current = st->current;
}

static void ind_reset(CircuitElm *e)
{
    IndState *st = (IndState *)e->state;
    elm_reset(e);
    e->volts[0] = e->volts[1] = e->curcount = 0;
    st->current = e->params[LF_INITIALI];
    st->curSourceValue = st->current;
}

static void ind_destroy(CircuitElm *e)
{
    free(e->state);
    free(e->params);
    free(e);
}

static void ind_dump(CircuitElm *e, char *buf, size_t n)
{
    IndState *st = (IndState *)e->state;
    snprintf(buf, n, "l %d %d %d %d %d %.12g %.12g %.12g",
             e->x, e->y, e->x2, e->y2, e->flags,
             e->params[LF_INDUCTANCE], st->current, e->params[LF_INITIALI]);
}

CircuitElm *inductor_create(int x, int y, int x2, int y2, double l)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_INDUCTOR;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->paramCount = 2;
    e->params = (double *)calloc(2, sizeof(double));
    e->params[LF_INDUCTANCE] = (l > 0) ? l : 1.0;
    e->params[LF_INITIALI] = 0.0;

    IndState *st = (IndState *)calloc(1, sizeof(IndState));
    st->current = 0;
    st->curSourceValue = 0;
    e->state = st;

    e->setPoints = ind_set_points;
    e->stamp = ind_stamp;
    e->doStep = ind_do_step;
    e->startIteration = ind_start_iteration;
    e->calculateCurrent = ind_calc_current;
    e->reset = ind_reset;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = ind_dump;
    e->destroy = ind_destroy;

    ind_set_points(e);
    return e;
}
