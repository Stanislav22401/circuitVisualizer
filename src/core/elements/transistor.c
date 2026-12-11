/*
 * core/elements/transistor.c — биполярный транзистор (NPN/PNP).
 *
 * Нелинейный элемент: модель Эберса–Молла (порт из TransistorElm.java,
 * упрощённая DC-модель без Early-напряжения, roll-off и утечек базы).
 * Три вывода: 0 = база, 1 = коллектор, 2 = эмиттер.
 *
 * Параметры модели по умолчанию ("default"): satCur = 1e-13,
 * emissionCoeffF = emissionCoeffR = 1, betaR = 1.
 */
#include <stdlib.h>
#include <math.h>

#include "elements.h"
#include "../sim.h"

#define TR_VT 0.025865

typedef struct TransState {
    double satCur;
    double emissionCoeffF;
    double emissionCoeffR;
    double betaR;
    double vcrit;
    double lastvbc, lastvbe;
    double ic, ib, ie;
} TransState;

static void trans_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_set_bbox(e, 16);
}

static void trans_draw(CircuitElm *e, Gfx *g)
{
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));

    Point base = elm_get_post(e, 0);
    Point coll = elm_get_post(e, 1);
    Point emit = elm_get_post(e, 2);

    /* База -> середина базы. */
    Point center;
    elm_interp_point(base, coll, &center, 0.5);
    center.x = base.x + (coll.x - base.x) / 2;
    center.y = base.y + (coll.y - base.y) / 2;

    /* Окружность. */
    g->setColor(g, GFX_GRAY);
    g->drawOval(g, center.x - 16, center.y - 16, 32, 32);

    /* Вертикальная база. */
    Point btop, bbot;
    elm_interp_point_g(base, coll, &btop, 0.4, 8);
    elm_interp_point_g(base, coll, &bbot, 0.4, -8);
    g->setColor(g, elm_voltage_color(e->volts[0]));
    gfx_draw_thick_line(g, btop.x, btop.y, bbot.x, bbot.y);
    gfx_draw_thick_line(g, base.x, base.y, btop.x, btop.y);

    /* Коллектор и эмиттер. */
    g->setColor(g, elm_voltage_color(e->volts[1]));
    gfx_draw_thick_line(g, btop.x, btop.y, coll.x, coll.y);
    g->setColor(g, elm_voltage_color(e->volts[2]));
    gfx_draw_thick_line(g, bbot.x, bbot.y, emit.x, emit.y);

    elm_draw_posts(e, g);
}

/* Позиции выводов: 0 — база (point1), 1 — коллектор, 2 — эмиттер.
 * Коллектор и эмиттер смещены перпендикулярно у point2. */
static Point trans_get_post(CircuitElm *e, int n)
{
    Point p;
    if (n == 0)
        return e->point1;

    double pnp = (e->flags & 1) ? -1.0 : 1.0;
    int hs2 = (int)(16 * e->dsign * pnp);
    if (n == 1) {
        /* коллектор: перпендикуляр +hs2 у point2 */
        elm_interp_point_g(e->point1, e->point2, &p, 1, hs2);
        return p;
    }
    /* эмиттер: перпендикуляр -hs2 у point2 */
    elm_interp_point_g(e->point1, e->point2, &p, 1, -hs2);
    return p;
}

static int trans_post_count(CircuitElm *e)
{
    (void)e;
    return 3;
}

static double trans_limit_step(TransState *st, CircuitSim *sim,
                               double vnew, double vold)
{
    if (vnew > st->vcrit && fabs(vnew - vold) > (TR_VT + TR_VT)) {
        if (vold > 0) {
            double arg = 1 + (vnew - vold) / TR_VT;
            if (arg > 0)
                vnew = vold + TR_VT * log(arg);
            else
                vnew = st->vcrit;
        } else {
            vnew = TR_VT * log(vnew / TR_VT);
        }
        sim->converged = 0;
    }
    return vnew;
}

static void trans_stamp(CircuitElm *e, CircuitSim *sim)
{
    stamp_non_linear(sim, e->nodes[0]);
    stamp_non_linear(sim, e->nodes[1]);
    stamp_non_linear(sim, e->nodes[2]);
}

static void trans_do_step(CircuitElm *e, CircuitSim *sim)
{
    TransState *st = (TransState *)e->state;
    double pnp = (e->flags & 1) ? -1.0 : 1.0;   /* бит 0: 1 — PNP */
    double beta = e->params[0];

    double vbc = pnp * (e->volts[0] - e->volts[1]);
    double vbe = pnp * (e->volts[0] - e->volts[2]);
    if (fabs(vbc - st->lastvbc) > 0.01 || fabs(vbe - st->lastvbe) > 0.01)
        sim->converged = 0;

    double gmin = 1e-12;
    if (sim->subIterations > 100) {
        gmin = exp(-9 * log(10.0) * (1 - sim->subIterations / 300.0));
        if (gmin > 0.1)
            gmin = 0.1;
    }

    vbc = trans_limit_step(st, sim, vbc, st->lastvbc);
    vbe = trans_limit_step(st, sim, vbe, st->lastvbe);
    st->lastvbc = vbc;
    st->lastvbe = vbe;

    double csat = st->satCur;
    double vtn = TR_VT * st->emissionCoeffF;
    double vtr = TR_VT * st->emissionCoeffR;

    double cbe, gbe, cbc, gbc;
    if (vbe > -5 * vtn) {
        double evbe = exp(vbe / vtn);
        cbe = csat * (evbe - 1) + gmin * vbe;
        gbe = csat * evbe / vtn + gmin;
    } else {
        gbe = -csat / vbe + gmin;
        cbe = gbe * vbe;
    }
    if (vbc > -5 * vtr) {
        double evbc = exp(vbc / vtr);
        cbc = csat * (evbc - 1) + gmin * vbc;
        gbc = csat * evbc / vtr + gmin;
    } else {
        gbc = -csat / vbc + gmin;
        cbc = gbc * vbc;
    }

    double qb = 1;   /* Early/roll-off отключены (по умолчанию 0) */

    double cc = (cbe - cbc) / qb - cbc / st->betaR;
    double cb = cbe / beta + cbc / st->betaR;

    st->ic = pnp * cc;
    st->ib = pnp * cb;
    st->ie = pnp * (-cc - cb);

    double gpi = gbe / beta;
    double gmu = gbc / st->betaR;
    double go = gbc / qb;
    double gm = (gbe / qb) - go;

    double ceqbe = pnp * (cc + cb - vbe * (gm + go + gpi) + vbc * go);
    double ceqbc = pnp * (-cc + vbe * (gm + go) - vbc * (gmu + go));

    if (!dbl_finite(st->ib) || !dbl_finite(st->ic)) {
        sim->stopFlag = 1;
        sim->stopMessage = "infinite transistor current";
        return;
    }

    /* Штампы матрицы: 0 — база, 1 — коллектор, 2 — эмиттер. */
    stamp_matrix(sim, e->nodes[1], e->nodes[1], gmu + go);
    stamp_matrix(sim, e->nodes[1], e->nodes[0], -gmu + gm);
    stamp_matrix(sim, e->nodes[1], e->nodes[2], -gm - go);
    stamp_matrix(sim, e->nodes[0], e->nodes[0], gpi + gmu);
    stamp_matrix(sim, e->nodes[0], e->nodes[2], -gpi);
    stamp_matrix(sim, e->nodes[0], e->nodes[1], -gmu);
    stamp_matrix(sim, e->nodes[2], e->nodes[0], -gpi - gm);
    stamp_matrix(sim, e->nodes[2], e->nodes[1], -go);
    stamp_matrix(sim, e->nodes[2], e->nodes[2], gpi + gm + go);

    stamp_right_side(sim, e->nodes[0], -ceqbe - ceqbc);
    stamp_right_side(sim, e->nodes[1], ceqbc);
    stamp_right_side(sim, e->nodes[2], ceqbe);
}

static void trans_calc_current(CircuitElm *e)
{
    TransState *st = (TransState *)e->state;
    e->current = st->ic;   /* ток коллектора */
}

static double trans_current_into_node(CircuitElm *e, int n)
{
    TransState *st = (TransState *)e->state;
    /* 0 — база, 1 — коллектор, 2 — эмиттер (как TransistorElm.java). */
    if (n == 0)
        return -st->ib;
    if (n == 1)
        return -st->ic;
    return -st->ie;
}

static int trans_non_linear(CircuitElm *e)
{
    (void)e;
    return 1;
}

static void trans_reset(CircuitElm *e)
{
    TransState *st = (TransState *)e->state;
    e->volts[0] = e->volts[1] = e->volts[2] = 0;
    st->lastvbc = st->lastvbe = 0;
    e->curcount = 0;
}

static void trans_destroy(CircuitElm *e)
{
    free(e->state);
    free(e->params);
    free(e);
}

static void trans_dump(CircuitElm *e, char *buf, size_t n)
{
    TransState *st = (TransState *)e->state;
    double pnp = (e->flags & 1) ? -1.0 : 1.0;
    snprintf(buf, n, "t %d %d %d %d %d %d %.12g %.12g %.12g",
             e->x, e->y, e->x2, e->y2, e->flags,
             (int)pnp, st->lastvbe, st->lastvbc, e->params[0]);
}

/* pnp = 0 (NPN) или 1 (PNP). */
CircuitElm *transistor_create(int x, int y, int x2, int y2, int pnp)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_TRANSISTOR;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->flags = pnp ? 1 : 0;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = e->nodes[2] = -1;

    e->paramCount = 1;
    e->params = (double *)malloc(sizeof(double));
    e->params[0] = 100.0;    /* beta */

    TransState *st = (TransState *)calloc(1, sizeof(TransState));
    st->satCur = 1e-13;
    st->emissionCoeffF = 1;
    st->emissionCoeffR = 1;
    st->betaR = 1;
    st->vcrit = TR_VT * log(TR_VT / (sqrt(2.0) * st->satCur));
    e->state = st;

    e->setPoints = trans_set_points;
    e->draw = trans_draw;
    e->stamp = trans_stamp;
    e->doStep = trans_do_step;
    e->calculateCurrent = trans_calc_current;
    e->getCurrentIntoNode = trans_current_into_node;
    e->reset = trans_reset;
    e->getPostCount = trans_post_count;
    e->getPost = trans_get_post;
    e->nonLinear = trans_non_linear;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = trans_dump;
    e->destroy = trans_destroy;

    trans_set_points(e);
    return e;
}
