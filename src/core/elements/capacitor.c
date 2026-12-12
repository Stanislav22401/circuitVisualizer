/*
 * core/elements/capacitor.c — конденсатор.
 *
 * Компаньон-модель (Нортон): источник тока параллельно резистору.
 *   - трапециевидное интегрирование (по умолчанию): R = dt/(2C);
 *   - обратный Эйлер (флаг FLAG_BACK_EULER):       R = dt/C.
 *
 * Порт из CapacitorElm.java (без последовательного сопротивления для MVP).
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

#define CF_CAPACITANCE  0
#define CF_INITIALV    1

/* Флаги. */
#define FLAG_BACK_EULER 2

typedef struct CapState {
    double voltdiff;        /* напряжение на конденсаторе (состояние) */
    double compResistance;  /* сопротивление компаньон-модели */
    double curSourceValue;  /* ток источника компаньон-модели */
    int    capNode2;        /* второй узел модели (для MVP = 1) */
} CapState;

static void cap_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    double f = (e->dn / 2 - 4) / (e->dn == 0 ? 1 : e->dn);
    elm_interp_point(e->point1, e->point2, &e->lead1, f);
    elm_interp_point(e->point1, e->point2, &e->lead2, 1 - f);
    elm_set_bbox(e, 12);
}

static void cap_draw(CircuitElm *e, Gfx *g)
{
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));
    gfx_draw_thick_line(g, e->point1.x, e->point1.y, e->lead1.x, e->lead1.y);
    g->setColor(g, elm_voltage_color(e->volts[1]));
    gfx_draw_thick_line(g, e->point2.x, e->point2.y, e->lead2.x, e->lead2.y);

    /* Две пластины перпендикулярно линии. */
    Point qa, qb;
    elm_interp_point_g(e->point1, e->point2, &qa, 0.5, 12);
    elm_interp_point_g(e->point1, e->point2, &qb, 0.5, -12);
    double ux = (e->point2.x - e->point1.x) / (e->dn == 0 ? 1 : e->dn);
    double uy = (e->point2.y - e->point1.y) / (e->dn == 0 ? 1 : e->dn);

    int ax = (int)(qa.x + ux * -3), ay = (int)(qa.y + uy * -3);
    int bx = (int)(qb.x + ux * -3), by = (int)(qb.y + uy * -3);
    int cx = (int)(qa.x + ux * 3),  cy = (int)(qa.y + uy * 3);
    int dx = (int)(qb.x + ux * 3),  dy = (int)(qb.y + uy * 3);

    g->setColor(g, elm_voltage_color(e->volts[0]));
    gfx_draw_thick_line(g, ax, ay, bx, by);
    g->setColor(g, elm_voltage_color(e->volts[1]));
    gfx_draw_thick_line(g, cx, cy, dx, dy);

    /* Анимация тока: точки идут по «усам» (как drawDots в circuitjs1).
     * Порядок концов важен: точка1→lead1 и точка2→lead2, тогда ток течёт
     * от одного контакта к другому, а не растекается из центра. */
    elm_draw_dots(g, e->point1, e->lead1, e->curcount);
    elm_draw_dots(g, e->point2, e->lead2, -e->curcount);
    elm_draw_posts(e, g);
}

static int cap_is_trapezoidal(CircuitElm *e)
{
    return (e->flags & FLAG_BACK_EULER) == 0;
}

static void cap_stamp(CircuitElm *e, CircuitSim *sim)
{
    CapState *st = (CapState *)e->state;
    double cap = e->params[CF_CAPACITANCE];
    st->capNode2 = 1;

    if (cap_is_trapezoidal(e))
        st->compResistance = sim->timeStep / (2 * cap);
    else
        st->compResistance = sim->timeStep / cap;

    stamp_resistor(sim, e->nodes[0], e->nodes[st->capNode2], st->compResistance);
    stamp_right_side(sim, e->nodes[0], 0);
    stamp_right_side(sim, e->nodes[st->capNode2], 0);
}

static void cap_start_iteration(CircuitElm *e, CircuitSim *sim)
{
    (void)sim;
    CapState *st = (CapState *)e->state;
    if (cap_is_trapezoidal(e))
        st->curSourceValue = -st->voltdiff / st->compResistance - e->current;
    else
        st->curSourceValue = -st->voltdiff / st->compResistance;
}

static void cap_do_step(CircuitElm *e, CircuitSim *sim)
{
    CapState *st = (CapState *)e->state;
    stamp_current_source(sim, e->nodes[0], e->nodes[st->capNode2], st->curSourceValue);
}

static void cap_step_finished(CircuitElm *e, CircuitSim *sim)
{
    (void)sim;
    CapState *st = (CapState *)e->state;
    st->voltdiff = e->volts[0] - e->volts[st->capNode2];
    e->current = st->voltdiff / st->compResistance + st->curSourceValue;
}

static void cap_calc_current(CircuitElm *e)
{
    CapState *st = (CapState *)e->state;
    if (st->compResistance > 0)
        e->current = (e->volts[0] - e->volts[st->capNode2]) / st->compResistance
                     + st->curSourceValue;
}

static void cap_set_node_voltage(CircuitElm *e, int n, double v)
{
    /* Не пересчитываем ток здесь: это делается в stepFinished. */
    e->volts[n] = v;
}

static void cap_reset(CircuitElm *e)
{
    CapState *st = (CapState *)e->state;
    elm_reset(e);
    e->current = e->curcount = st->curSourceValue = 0;
    st->voltdiff = e->params[CF_INITIALV];
}

static void cap_destroy(CircuitElm *e)
{
    free(e->state);
    free(e->params);
    free(e);
}

static void cap_dump(CircuitElm *e, char *buf, size_t n)
{
    CapState *st = (CapState *)e->state;
    snprintf(buf, n, "c %d %d %d %d %d %.12g %.12g %.12g",
             e->x, e->y, e->x2, e->y2, e->flags,
             e->params[CF_CAPACITANCE], st->voltdiff, e->params[CF_INITIALV]);
}

CircuitElm *capacitor_create(int x, int y, int x2, int y2, double c)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_CAPACITOR;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->paramCount = 2;
    e->params = (double *)calloc(2, sizeof(double));
    e->params[CF_CAPACITANCE] = (c > 0) ? c : 1e-5;
    e->params[CF_INITIALV] = 1e-3;

    CapState *st = (CapState *)calloc(1, sizeof(CapState));
    st->voltdiff = e->params[CF_INITIALV];
    e->state = st;

    e->setPoints = cap_set_points;
    e->draw = cap_draw;
    e->stamp = cap_stamp;
    e->doStep = cap_do_step;
    e->startIteration = cap_start_iteration;
    e->stepFinished = cap_step_finished;
    e->calculateCurrent = cap_calc_current;
    e->reset = cap_reset;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = cap_set_node_voltage;
    e->dump = cap_dump;
    e->destroy = cap_destroy;

    cap_set_points(e);
    return e;
}
