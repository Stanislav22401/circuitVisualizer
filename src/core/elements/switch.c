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

/* Смещение переключаемой линии от прямой между контактами (как openhs
 * в circuitjs1) и её оттенок. Линия рисуется контрастным цветом, чтобы
 * выключатель не сливался с обычным проводом. */
#define SW_OPEN_HS   16
#define SW_CLOSED_HS 2
#define SW_LINE_COLOR GFX_BLACK

static void switch_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_calc_leads(e, 32);
    /* Область переключения по клику = bbox. Запас вдвое меньше обычного,
     * чтобы клик по выключателю не задевал соседние элементы. */
    elm_set_bbox(e, 8);
}

static void switch_draw(CircuitElm *e, Gfx *g)
{
    int closed = (e->flags & 1) == 0;

    /* Усы рисуем цветом напряжения, как у прочих двухвыводных элементов. */
    g->setColor(g, e->selected ? GFX_SELECT : elm_voltage_color(e->volts[0]));
    gfx_draw_thick_line(g, e->point1.x, e->point1.y, e->lead1.x, e->lead1.y);
    gfx_draw_thick_line(g, e->lead2.x, e->lead2.y, e->point2.x, e->point2.y);

    /* Переключаемая линия смещена перпендикулярно от прямой между
     * контактами (как openhs в circuitjs1), поэтому выключатель не
     * сливается с обычным проводом: замкнут — чуть в стороне (на 2),
     * разомкнут — откинута на openhs. Нормаль (dy,-dx) даёт смещение
     * вверх и зеркалит сторону рычага относительно прежней отрисовки. */
    int hs1 = closed ? SW_CLOSED_HS : 0;
    int hs2 = closed ? SW_CLOSED_HS : SW_OPEN_HS;
    Point ps, ps2;
    elm_interp_point_g(e->lead1, e->lead2, &ps, 0, hs1);
    elm_interp_point_g(e->lead1, e->lead2, &ps2, 1, hs2);

    /* Отдельный оттенок, чтобы переключаемая линия отличалась от провода. */
    g->setColor(g, e->selected ? GFX_SELECT : SW_LINE_COLOR);
    gfx_draw_thick_line(g, ps.x, ps.y, ps2.x, ps2.y);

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

/* Попадает ли точка в зону переключения — прямоугольник, натянутый на
 * lead1, lead2 и точку, смещённую от lead1 на openhs (как getSwitchRect
 * в circuitjs1). Клик по усам вне этой зоны считается обычным кликом по
 * элементу (выделение/перемещение), а не переключением. */
int elm_switch_in_toggle_zone(CircuitElm *e, int px, int py)
{
    Point ps;
    elm_interp_point_g(e->lead1, e->lead2, &ps, 0, SW_OPEN_HS);

    int mnx = e->lead1.x, mny = e->lead1.y;
    int mxx = e->lead1.x, mxy = e->lead1.y;
    if (e->lead2.x < mnx) mnx = e->lead2.x;
    if (e->lead2.y < mny) mny = e->lead2.y;
    if (e->lead2.x > mxx) mxx = e->lead2.x;
    if (e->lead2.y > mxy) mxy = e->lead2.y;
    if (ps.x < mnx) mnx = ps.x;
    if (ps.y < mny) mny = ps.y;
    if (ps.x > mxx) mxx = ps.x;
    if (ps.y > mxy) mxy = ps.y;

    return px >= mnx && px <= mxx && py >= mny && py <= mxy;
}

int elm_switch_is_closed(CircuitElm *e)
{
    return (e->flags & 1) == 0;
}
