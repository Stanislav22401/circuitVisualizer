/*
 * core/elements/diode.c — диод.
 *
 * Нелинейный элемент: уравнение Шокли, линеаризуемое на каждой итерации
 * Ньютона (проводимость geq + эквивалентный ток nc). Порт из Diode.java
 * (модель по умолчанию, без пробоя Зенера и последовательного сопротивления).
 *
 * Параметры модели по умолчанию (DiodeModel "default"):
 *   saturationCurrent  = 1.7143528192808883e-7
 *   emissionCoefficient = 2
 */
#include <stdlib.h>
#include <math.h>

#include "elements.h"
#include "../sim.h"

/* Тепловой потенциал при 27 °C (SPICE). */
#define DIODE_VT 0.025865

#define DEFAULT_SAT_CURRENT 1.7143528192808883e-7
#define DEFAULT_EMISSION    2.0

typedef struct DiodeState {
    double vscale;      /* emcoef * vt */
    double vdcoef;      /* 1 / vscale */
    double leakage;     /* ток насыщения */
    double vcrit;       /* критическое напряжение для ограничения шага */
    double lastvoltdiff;
} DiodeState;

static void diode_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_calc_leads(e, 16);
    elm_set_bbox(e, 8);
}

static void diode_draw(CircuitElm *e, Gfx *g)
{
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));
    elm_draw_leads(e, g);

    /* Треугольник (анод) вершиной к катоду. */
    Point a, b;
    elm_interp_point_g(e->lead1, e->lead2, &a, 0.5, 8);
    elm_interp_point_g(e->lead1, e->lead2, &b, 0.5, -8);
    int xs[3] = { a.x, b.x, e->lead2.x };
    int ys[3] = { a.y, b.y, e->lead2.y };
    g->fillPolygon(g, xs, ys, 3);

    /* Катодная линия. */
    Point c1, c2;
    elm_interp_point_g(e->lead1, e->lead2, &c1, 1.0, 8);
    elm_interp_point_g(e->lead1, e->lead2, &c2, 1.0, -8);
    g->setColor(g, elm_voltage_color(e->volts[1]));
    gfx_draw_thick_line(g, c1.x, c1.y, c2.x, c2.y);

    /* Анимация тока: точки по всему элементу (как doDots в circuitjs1). */
    elm_draw_dots(g, e->point1, e->point2, e->curcount);
    elm_draw_posts(e, g);
}

static double diode_limit_step(DiodeState *st, CircuitSim *sim,
                               double vnew, double vold)
{
    if (vnew > st->vcrit && fabs(vnew - vold) > (st->vscale + st->vscale)) {
        if (vold > 0) {
            double arg = 1 + (vnew - vold) / st->vscale;
            if (arg > 0)
                vnew = vold + st->vscale * log(arg);
            else
                vnew = st->vcrit;
        } else {
            vnew = st->vscale * log(vnew / st->vscale);
        }
        sim->converged = 0;
    }
    return vnew;
}

static void diode_stamp(CircuitElm *e, CircuitSim *sim)
{
    (void)e;
    stamp_non_linear(sim, e->nodes[0]);
    stamp_non_linear(sim, e->nodes[1]);
}

static void diode_do_step(CircuitElm *e, CircuitSim *sim)
{
    DiodeState *st = (DiodeState *)e->state;
    double voltdiff = e->volts[0] - e->volts[1];

    if (fabs(voltdiff - st->lastvoltdiff) > 0.01)
        sim->converged = 0;
    voltdiff = diode_limit_step(st, sim, voltdiff, st->lastvoltdiff);
    st->lastvoltdiff = voltdiff;

    /* Малая проводимость против вырожденной матрицы. */
    double gmin = st->leakage * 0.01;
    if (sim->subIterations > 100) {
        gmin = exp(-9 * log(10.0) * (1 - sim->subIterations / 3000.0));
        if (gmin > 0.1)
            gmin = 0.1;
    }

    double eval = exp(voltdiff * st->vdcoef);
    double geq = st->vdcoef * st->leakage * eval + gmin;
    double nc = (eval - 1) * st->leakage - geq * voltdiff;
    stamp_conductance(sim, e->nodes[0], e->nodes[1], geq);
    stamp_current_source(sim, e->nodes[0], e->nodes[1], nc);
}

static void diode_calc_current(CircuitElm *e)
{
    DiodeState *st = (DiodeState *)e->state;
    double voltdiff = e->volts[0] - e->volts[1];
    e->current = st->leakage * (exp(voltdiff * st->vdcoef) - 1);
}

static int diode_non_linear(CircuitElm *e)
{
    (void)e;
    return 1;
}

static void diode_reset(CircuitElm *e)
{
    DiodeState *st = (DiodeState *)e->state;
    st->lastvoltdiff = 0;
    elm_reset(e);
}

static void diode_destroy(CircuitElm *e)
{
    free(e->state);
    free(e->params);
    free(e);
}

static void diode_dump(CircuitElm *e, char *buf, size_t n)
{
    DiodeState *st = (DiodeState *)e->state;
    snprintf(buf, n, "d %d %d %d %d %d %.12g",
             e->x, e->y, e->x2, e->y2, e->flags, st->leakage);
}

CircuitElm *diode_create(int x, int y, int x2, int y2)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_DIODE;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    DiodeState *st = (DiodeState *)calloc(1, sizeof(DiodeState));
    st->leakage = DEFAULT_SAT_CURRENT;
    st->vscale = DEFAULT_EMISSION * DIODE_VT;
    st->vdcoef = 1.0 / st->vscale;
    st->vcrit = st->vscale * log(st->vscale / (sqrt(2.0) * st->leakage));
    st->lastvoltdiff = 0;
    e->state = st;

    e->setPoints = diode_set_points;
    e->draw = diode_draw;
    e->stamp = diode_stamp;
    e->doStep = diode_do_step;
    e->calculateCurrent = diode_calc_current;
    e->reset = diode_reset;
    e->nonLinear = diode_non_linear;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = diode_dump;
    e->destroy = diode_destroy;

    diode_set_points(e);
    return e;
}
