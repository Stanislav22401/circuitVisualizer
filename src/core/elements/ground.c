/*
 * core/elements/ground.c — земля.
 *
 * Задаёт базовый узел схемы (node 0). Один вывод. В анализе схемы
 * (analyze_circuit) корень вывода земли всегда получает номер 0.
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

static void ground_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    /* Одноклементный символ: вторая точка смещена для отрисовки. */
    e->point2.x = e->x;
    e->point2.y = e->y;
    e->dn = 0;
    e->dx = 0;
    e->dy = 0;
    elm_set_bbox(e, 11);
}

static int ground_post_count(CircuitElm *e)
{
    (void)e;
    return 1;
}

static void ground_draw(CircuitElm *e, Gfx *g)
{
    g->setColor(g, e->selected ? GFX_SELECT : GFX_BLACK);
    gfx_draw_thick_line(g, e->point1.x, e->point1.y, e->point1.x, e->point1.y + 12);
    /* Три горизонтальные линии символа земли. */
    int widths[3] = { 20, 12, 4 };
    for (int i = 0; i < 3; i++) {
        int y = e->point1.y + 12 + i * 5;
        gfx_draw_thick_line(g, e->point1.x - widths[i] / 2, y,
                            e->point1.x + widths[i] / 2, y);
    }
    elm_draw_posts(e, g);
}

static void ground_destroy(CircuitElm *e)
{
    free(e->params);
    free(e);
}

static void ground_dump(CircuitElm *e, char *buf, size_t n)
{
    snprintf(buf, n, "g %d %d %d %d %d",
             e->x, e->y, e->x, e->y, e->flags);
}

CircuitElm *ground_create(int x, int y, int x2, int y2)
{
    (void)x2;
    (void)y2;
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_GROUND;
    e->x = x;  e->y = y;
    e->x2 = x; e->y2 = y;
    e->voltSource = -1;
    e->nodes[0] = -1;

    e->setPoints = ground_set_points;
    e->draw = ground_draw;
    e->getPostCount = ground_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = ground_dump;
    e->destroy = ground_destroy;

    ground_set_points(e);
    return e;
}
