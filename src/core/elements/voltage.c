/*
 * core/elements/voltage.c — источник напряжения.
 *
 * Поддерживает два режима:
 *   - DC  (ELM_VOLTAGE_DC):   постоянное напряжение;
 *   - Sine (ELM_VOLTAGE_SINE): синусоидальное, обновляется каждый шаг.
 *
 * Порт из VoltageElm.java (только нужные MVP-режимы).
 */
#include <stdlib.h>
#include <math.h>

#include "elements.h"
#include "../sim.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Индексы параметров. */
#define VF_WAVEFORM   0
#define VF_FREQUENCY  1
#define VF_MAXVOLTAGE 2
#define VF_BIAS       3
#define VF_PHASE      4

/* Значения waveform. */
#define WF_DC   0
#define WF_SINE 1

static void voltage_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    int wf = (int)e->params[VF_WAVEFORM];
    /* Для DC (батарея) пластины ставятся близко друг к другу — как в
     * circuitjs1 (calcLeads(8)); для круговых форм «усы» доходят до края
     * окружности (calcLeads(circleSize*2), circleSize = 17). */
    elm_calc_leads(e, wf == WF_DC ? 8 : 34);
    elm_set_bbox(e, 17);
}

static void voltage_draw(CircuitElm *e, Gfx *g)
{
    int wf = (int)e->params[VF_WAVEFORM];
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));
    elm_draw_leads(e, g);

    Point mid;
    elm_interp_point(e->lead1, e->lead2, &mid, 0.5);

    if (wf == WF_DC) {
        /* Символ батареи: короткая пластина у lead1, длинная — у lead2.
         * Обе перпендикулярны оси элемента, поэтому наклоняются вместе
         * с ним (аналог interpPoint2 в circuitjs1). */
        Point ps1, ps2;
        g->setColor(g, elm_voltage_color(e->volts[0]));
        elm_interp_point_g(e->lead1, e->lead2, &ps1, 0, 10);
        elm_interp_point_g(e->lead1, e->lead2, &ps2, 0, -10);
        gfx_draw_thick_line(g, ps1.x, ps1.y, ps2.x, ps2.y);

        g->setColor(g, elm_voltage_color(e->volts[1]));
        elm_interp_point_g(e->lead1, e->lead2, &ps1, 1, 16);
        elm_interp_point_g(e->lead1, e->lead2, &ps2, 1, -16);
        gfx_draw_thick_line(g, ps1.x, ps1.y, ps2.x, ps2.y);
    } else {
        /* Окружность с волной. */
        g->setColor(g, GFX_GRAY);
        g->drawOval(g, mid.x - 17, mid.y - 17, 34, 34);
        g->drawString(g, "~", mid.x - 5, mid.y + 6);
    }

    /* Анимация тока (как в circuitjs1): для DC точки идут по всему
     * элементу, для круглых форм — только по «усам». */
    if (wf == WF_DC) {
        elm_draw_dots(g, e->point1, e->point2, e->curcount);
    } else {
        elm_draw_dots(g, e->point1, e->lead1, e->curcount);
        elm_draw_dots(g, e->lead2, e->point2, -e->curcount);
    }
    elm_draw_posts(e, g);
}

static double voltage_get_voltage(CircuitElm *e, CircuitSim *sim)
{
    int wf = (int)e->params[VF_WAVEFORM];
    double maxVoltage = e->params[VF_MAXVOLTAGE];
    double bias = e->params[VF_BIAS];

    if (wf == WF_DC)
        return maxVoltage + bias;

    double frequency = e->params[VF_FREQUENCY];
    double phaseShift = e->params[VF_PHASE];
    double w = 2 * M_PI * sim->t * frequency + phaseShift;
    return sin(w) * maxVoltage + bias;
}

static void voltage_stamp(CircuitElm *e, CircuitSim *sim)
{
    int wf = (int)e->params[VF_WAVEFORM];
    if (wf == WF_DC)
        stamp_voltage_source(sim, e->nodes[0], e->nodes[1], e->voltSource,
                             voltage_get_voltage(e, sim));
    else
        stamp_voltage_source_noval(sim, e->nodes[0], e->nodes[1], e->voltSource);
}

static void voltage_do_step(CircuitElm *e, CircuitSim *sim)
{
    int wf = (int)e->params[VF_WAVEFORM];
    if (wf != WF_DC)
        update_voltage_source(sim, e->voltSource, voltage_get_voltage(e, sim));
}

static int voltage_vs_count(CircuitElm *e)
{
    (void)e;
    return 1;
}

static void voltage_set_vs(CircuitElm *e, int n, int vs)
{
    (void)n;
    e->voltSource = vs;
}

static void voltage_calc_current(CircuitElm *e)
{
    /* Ток источника задаётся ядром через setCurrent (строка матрицы). */
    (void)e;
}

static void voltage_reset(CircuitElm *e)
{
    e->curcount = 0;
}

static void voltage_destroy(CircuitElm *e)
{
    free(e->params);
    free(e);
}

static void voltage_dump(CircuitElm *e, char *buf, size_t n)
{
    snprintf(buf, n, "v %d %d %d %d %d %d %.12g %.12g %.12g %.12g",
             e->x, e->y, e->x2, e->y2, e->flags,
             (int)e->params[VF_WAVEFORM], e->params[VF_FREQUENCY],
             e->params[VF_MAXVOLTAGE], e->params[VF_BIAS], e->params[VF_PHASE]);
}

/* Общий конструктор. waveform: WF_DC или WF_SINE. */
static CircuitElm *voltage_create(int x, int y, int x2, int y2, int waveform)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = (waveform == WF_DC) ? ELM_VOLTAGE_DC : ELM_VOLTAGE_SINE;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->paramCount = 5;
    e->params = (double *)calloc(5, sizeof(double));
    e->params[VF_WAVEFORM]   = waveform;
    e->params[VF_FREQUENCY]  = 40.0;    /* Гц */
    e->params[VF_MAXVOLTAGE] = 5.0;     /* В */
    e->params[VF_BIAS]       = 0.0;
    e->params[VF_PHASE]      = 0.0;

    e->setPoints = voltage_set_points;
    e->draw = voltage_draw;
    e->stamp = voltage_stamp;
    e->doStep = voltage_do_step;
    e->calculateCurrent = voltage_calc_current;
    e->reset = voltage_reset;
    e->getPostCount = elm_default_post_count;
    e->getVoltageSourceCount = voltage_vs_count;
    e->setVoltageSource = voltage_set_vs;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = voltage_dump;
    e->destroy = voltage_destroy;

    voltage_set_points(e);
    return e;
}

CircuitElm *voltage_dc_create(int x, int y, int x2, int y2)
{
    return voltage_create(x, y, x2, y2, WF_DC);
}

CircuitElm *voltage_sine_create(int x, int y, int x2, int y2)
{
    return voltage_create(x, y, x2, y2, WF_SINE);
}
