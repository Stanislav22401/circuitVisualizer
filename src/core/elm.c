/*
 * core/elm.c — базовый элемент схемы: геометрия, помощники, диспетчеризация.
 *
 * Реализует общие для всех компонентов операции, соответствующие базовому
 * классу CircuitElm в оригинале: setPoints, interpPoint, calcLeads, getPost,
 * работа с ограничивающим прямоугольником, поворот/отражение.
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "elm.h"

int elm_sign(int x)
{
    return (x < 0) ? -1 : (x == 0) ? 0 : 1;
}

void elm_interp_point(Point a, Point b, Point *c, double f)
{
    c->x = (int)floor(a.x * (1 - f) + b.x * f + .48);
    c->y = (int)floor(a.y * (1 - f) + b.y * f + .48);
}

void elm_interp_point_g(Point a, Point b, Point *c, double f, double g)
{
    int gx = b.y - a.y;
    int gy = a.x - b.x;
    g /= sqrt((double)(gx * gx + gy * gy));
    c->x = (int)floor(a.x * (1 - f) + b.x * f + g * gx + .48);
    c->y = (int)floor(a.y * (1 - f) + b.y * f + g * gy + .48);
}

void elm_set_bbox(CircuitElm *e, int hs)
{
    int x1 = e->point1.x, y1 = e->point1.y;
    int x2 = e->point2.x, y2 = e->point2.y;
    int mnx = x1 < x2 ? x1 : x2;
    int mny = y1 < y2 ? y1 : y2;
    int mxx = x1 > x2 ? x1 : x2;
    int mxy = y1 > y2 ? y1 : y2;
    e->bbox[0] = mnx - hs;
    e->bbox[1] = mny - hs;
    e->bbox[2] = mxx + hs;
    e->bbox[3] = mxy + hs;
}

void elm_base_set_points(CircuitElm *e)
{
    e->dx = e->x2 - e->x;
    e->dy = e->y2 - e->y;
    e->dn = sqrt((double)(e->dx * e->dx + e->dy * e->dy));
    e->dpx1 = (e->dn == 0) ? 0 : e->dy / e->dn;
    e->dpy1 = (e->dn == 0) ? 0 : -e->dx / e->dn;
    e->dsign = (e->dy == 0) ? elm_sign(e->dx) : elm_sign(e->dy);
    e->point1.x = e->x;  e->point1.y = e->y;
    e->point2.x = e->x2; e->point2.y = e->y2;
    e->lead1 = e->point1;
    e->lead2 = e->point2;
}

void elm_calc_leads(CircuitElm *e, int len)
{
    if (e->dn < len || len == 0) {
        e->lead1 = e->point1;
        e->lead2 = e->point2;
        return;
    }
    elm_interp_point(e->point1, e->point2, &e->lead1, (e->dn - len) / (2 * e->dn));
    elm_interp_point(e->point1, e->point2, &e->lead2, (e->dn + len) / (2 * e->dn));
}

Point elm_get_post(CircuitElm *e, int n)
{
    if (e->getPost)
        return e->getPost(e, n);
    if (n == 0)
        return e->point1;
    return e->point2;
}

int elm_default_post_count(CircuitElm *e)
{
    (void)e;
    return 2;
}

void elm_default_set_node_voltage(CircuitElm *e, int n, double v)
{
    if (n >= 0 && n < ELM_MAX_POSTS)
        e->volts[n] = v;
    if (e->calculateCurrent)
        e->calculateCurrent(e);
}

int elm_contains(CircuitElm *e, int px, int py)
{
    return px >= e->bbox[0] && px <= e->bbox[2] &&
           py >= e->bbox[1] && py <= e->bbox[3];
}

void elm_rotate(CircuitElm *e)
{
    /* Поворот на 90° вокруг первой точки: (dx,dy) -> (dy,-dx). */
    int dx = e->x2 - e->x;
    int dy = e->y2 - e->y;
    e->x2 = e->x + dy;
    e->y2 = e->y - dx;
    if (e->setPoints)
        e->setPoints(e);
}

void elm_flip(CircuitElm *e)
{
    int ox = e->x, oy = e->y;
    e->x = e->x2;
    e->y = e->y2;
    e->x2 = ox;
    e->y2 = oy;
    if (e->setPoints)
        e->setPoints(e);
}

void elm_reset(CircuitElm *e)
{
    int n = e->getPostCount ? e->getPostCount(e) : ELM_MAX_POSTS;
    for (int i = 0; i < n && i < ELM_MAX_POSTS; i++)
        e->volts[i] = 0;
    e->current = 0;
    e->curcount = 0;
}

void elm_dump(CircuitElm *e, char *buf, size_t n)
{
    if (e->dump) {
        e->dump(e, buf, n);
    } else {
        snprintf(buf, n, "%d %d %d %d %d %d",
                 e->type, e->x, e->y, e->x2, e->y2, e->flags);
    }
}

void elm_destroy(CircuitElm *e)
{
    if (!e)
        return;
    if (e->destroy) {
        e->destroy(e);
    } else {
        free(e->params);
        free(e);
    }
}
