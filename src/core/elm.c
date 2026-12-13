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

void elm_interp_point2(Point a, Point b, Point *c, Point *d, double f, double g)
{
    int gx = b.y - a.y;
    int gy = a.x - b.x;
    g /= sqrt((double)(gx * gx + gy * gy));
    c->x = (int)floor(a.x * (1 - f) + b.x * f + g * gx + .48);
    c->y = (int)floor(a.y * (1 - f) + b.y * f + g * gy + .48);
    d->x = (int)floor(a.x * (1 - f) + b.x * f - g * gx + .48);
    d->y = (int)floor(a.y * (1 - f) + b.y * f - g * gy + .48);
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
    /* Поворот на 90° по часовой стрелке вокруг первой точки:
     * (dx,dy) -> (-dy,dx) (экранные координаты, ось Y вниз). */
    int dx = e->x2 - e->x;
    int dy = e->y2 - e->y;
    e->x2 = e->x - dy;
    e->y2 = e->y + dx;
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

void elm_move_point(CircuitElm *e, int n, int dx, int dy)
{
    /* Защита от нулевого размера (как movePoint в circuitjs1). */
    int oldx = e->x, oldy = e->y, oldx2 = e->x2, oldy2 = e->y2;

    /* noDiagonal: элемент остаётся строго горизонтальным/вертикальным. */
    if (e->noDiagonal) {
        if (e->x == e->x2)
            dx = 0;
        else
            dy = 0;
    }

    if (n == 0) {
        e->x += dx;  e->y += dy;
    } else {
        e->x2 += dx; e->y2 += dy;
    }

    if (e->x == e->x2 && e->y == e->y2) {
        e->x = oldx;  e->y = oldy;
        e->x2 = oldx2; e->y2 = oldy2;
    }

    if (e->setPoints)
        e->setPoints(e);
}

int elm_handle_grabbed(CircuitElm *e, int px, int py, int deltaSq, int minSize)
{
    int dx = e->x2 - e->x, dy = e->y2 - e->y;
    if (dx * dx + dy * dy < minSize)
        return -1;

    int d0x = px - e->x, d0y = py - e->y;
    if (d0x * d0x + d0y * d0y <= deltaSq)
        return 0;

    if (e->getPostCount ? e->getPostCount(e) > 1 : 1) {
        int d1x = px - e->x2, d1y = py - e->y2;
        if (d1x * d1x + d1y * d1y <= deltaSq)
            return 1;
    }
    return -1;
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

/* ------------------------------------------------------------------ */
/* Общие помощники отрисовки                                           */
/* ------------------------------------------------------------------ */

int elm_distance(Point a, Point b)
{
    int dx = a.x - b.x;
    int dy = a.y - b.y;
    double d = sqrt((double)(dx * dx + dy * dy));
    return (int)(d + 0.5);
}

int dbl_finite(double v)
{
    /* NaN: v != v; бесконечность: |v| больше любого конечного. */
    if (v != v)
        return 0;
    if (v > 1.7976931348623157e308 || v < -1.7976931348623157e308)
        return 0;
    return 1;
}

GfxColor elm_voltage_color(double v)
{
    /* Диапазон отображения ±5 В, как voltageRange в оригинале. */
    const double range = 5.0;
    double t = v / range;
    if (t > 1.0) t = 1.0;
    if (t < -1.0) t = -1.0;

    int r, g, b;
    if (t >= 0) {
        /* серый -> зелёный */
        r = (int)(128 * (1 - t));
        g = (int)(128 + 127 * t);
        b = (int)(128 * (1 - t));
    } else {
        /* серый -> красный */
        double a = -t;
        r = (int)(128 + 127 * a);
        g = (int)(128 * (1 - a));
        b = (int)(128 * (1 - a));
    }
    return (GfxColor)((r << 16) | (g << 8) | b);
}

GfxColor elm_current_color(double i)
{
    /* Диапазон отображения ±0.01 А. */
    const double range = 0.01;
    double t = i / range;
    if (t > 1.0) t = 1.0;
    if (t < -1.0) t = -1.0;

    int r, g, b;
    if (t >= 0) {
        /* серый -> голубой */
        r = (int)(128 * (1 - t));
        g = (int)(128 + 127 * t);
        b = (int)(128 + 127 * t);
    } else {
        /* серый -> фиолетовый */
        double a = -t;
        r = (int)(128 + 127 * a);
        g = (int)(128 * (1 - a));
        b = (int)(128 + 127 * a);
    }
    return (GfxColor)((r << 16) | (g << 8) | b);
}

GfxColor elm_body_color(Gfx *g, double v, double i)
{
    return g->colorByCurrent ? elm_current_color(i) : elm_voltage_color(v);
}

void elm_draw_leads(CircuitElm *e, Gfx *g)
{
    g->setColor(g, elm_body_color(g, e->volts[0], e->current));
    gfx_draw_thick_line(g, e->point1.x, e->point1.y, e->lead1.x, e->lead1.y);
    g->setColor(g, elm_body_color(g, e->volts[1], e->current));
    gfx_draw_thick_line(g, e->lead2.x, e->lead2.y, e->point2.x, e->point2.y);
}

void elm_draw_post(Gfx *g, int x, int y)
{
    g->setColor(g, GFX_RED);
    g->fillOval(g, x - 3, y - 3, 7, 7);
}

double elm_get_current_into_node(CircuitElm *e, int n)
{
    if (e->getCurrentIntoNode)
        return e->getCurrentIntoNode(e, n);
    /* По умолчанию (как CircuitElm.getCurrentIntoNode): для двухвыводного
     * элемента ток «втекает» в вывод 0 и «вытекает» из вывода 1. */
    int pc = e->getPostCount ? e->getPostCount(e) : 2;
    if (n == 0 && pc == 2)
        return -e->current;
    return e->current;
}

void elm_draw_posts(CircuitElm *e, Gfx *g)
{
    int n = e->getPostCount ? e->getPostCount(e) : 2;
    for (int i = 0; i < n && i < ELM_MAX_POSTS; i++) {
        Point p = elm_get_post(e, i);
        elm_draw_post(g, p.x, p.y);
    }
}

/* ------------------------------------------------------------------ */
/* Анимация тока                                                       */
/* ------------------------------------------------------------------ */

#define CURRENT_TOO_FAST 100.0

/* Масштаб тока для скорости точек (аналог currentMult). */
#define ELM_CURRENT_MULT 1.7

void elm_update_dot_count(CircuitElm *e, int running)
{
    /* Элементы с несколькими ветвями (транзистор) ведут счётчики сами. */
    if (e->updateDotCount) {
        e->updateDotCount(e, running);
        return;
    }
    if (!running)
        return;
    double cadd = e->current * ELM_CURRENT_MULT;
    if (cadd > 6 || cadd < -6) {
        e->curcount = CURRENT_TOO_FAST;
        return;
    }
    if (e->curcount == CURRENT_TOO_FAST)
        e->curcount = 0;
    cadd = fmod(cadd, 8.0);
    e->curcount += cadd;
}

/* Обновить один счётчик точек: cur — ток, cc — прежнее значение (аналог
 * updateDotCount в circuitjs1). Возвращает новое значение. */
double elm_update_dot_count_1(double cur, double cc, int running)
{
    if (!running)
        return cc;
    double cadd = cur * ELM_CURRENT_MULT;
    if (cadd > 6 || cadd < -6)
        return CURRENT_TOO_FAST;
    if (cc == CURRENT_TOO_FAST)
        cc = 0;
    cadd = fmod(cadd, 8.0);
    return cc + cadd;
}

void elm_draw_dots(Gfx *g, Point a, Point b, double pos)
{
    if (!g->showDots || pos == 0)
        return;

    int dx = b.x - a.x;
    int dy = b.y - a.y;
    double dn = sqrt((double)(dx * dx + dy * dy));
    if (dn < 1)
        return;

    g->setColor(g, 0xFFFF00u);   /* жёлтые точки тока */

    int ds = 16;
    if (pos == CURRENT_TOO_FAST || pos == -CURRENT_TOO_FAST)
        pos = 0;
    pos = fmod(pos, ds);
    if (pos < 0)
        pos += ds;

    for (double di = pos; di < dn; di += ds) {
        int x0 = (int)(a.x + di * dx / dn);
        int y0 = (int)(a.y + di * dy / dn);
        g->fillRect(g, x0 - 2, y0 - 2, 4, 4);
    }
}

/* ------------------------------------------------------------------ */
/* Подписи значений                                                    */
/* ------------------------------------------------------------------ */

/* Отформатировать значение с приставкой (к, м, мк...). */
static void fmt_value(double v, const char *unit, char *out, size_t n)
{
    const char *prefix = "";
    double av = v < 0 ? -v : v;
    if (av >= 1e6)      { v /= 1e6; prefix = "M"; }
    else if (av >= 1e3) { v /= 1e3; prefix = "k"; }
    else if (av >= 1)   { prefix = ""; }
    else if (av >= 1e-3){ v *= 1e3; prefix = "m"; }
    else if (av >= 1e-6){ v *= 1e6; prefix = "\xC2\xB5"; } /* µ в UTF-8 */
    else if (av >= 1e-9){ v *= 1e9; prefix = "n"; }
    else                { v *= 1e12; prefix = "p"; }
    snprintf(out, n, "%.3g%s%s", v, prefix, unit);
}

void elm_value_text(CircuitElm *e, char *buf, size_t n)
{
    buf[0] = '\0';
    switch (e->type) {
    case ELM_RESISTOR:
        fmt_value(e->params[0], "\xCE\xA9", buf, n);   /* Ω в UTF-8 */
        break;
    case ELM_VOLTAGE_DC:
    case ELM_VOLTAGE_SINE: {
        double v = e->volts[0] - e->volts[1];
        fmt_value(v, "V", buf, n);
        break;
    }
    case ELM_CAPACITOR:
        fmt_value(e->params[0], "F", buf, n);
        break;
    case ELM_INDUCTOR:
        fmt_value(e->params[0], "H", buf, n);
        break;
    case ELM_DIODE:
    case ELM_TRANSISTOR: {
        double v = e->volts[0] - e->volts[1];
        fmt_value(v, "V", buf, n);
        break;
    }
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Редактирование параметров                                           */
/* ------------------------------------------------------------------ */

int elm_param_count(CircuitElm *e)
{
    switch (e->type) {
    case ELM_RESISTOR:     return 1;
    case ELM_CAPACITOR:    return 2;   /* C, начальное напряжение */
    case ELM_INDUCTOR:     return 2;   /* L, начальный ток */
    case ELM_VOLTAGE_DC:   return 2;   /* напряжение, bias */
    case ELM_VOLTAGE_SINE: return 3;   /* амплитуда, частота, фаза */
    case ELM_TRANSISTOR:   return 1;   /* beta */
    default:               return 0;
    }
}

const char *elm_param_name(CircuitElm *e, int i)
{
    switch (e->type) {
    case ELM_RESISTOR:
        return "Сопротивление";
    case ELM_CAPACITOR:
        return (i == 0) ? "Ёмкость" : "Начальное напряжение";
    case ELM_INDUCTOR:
        return (i == 0) ? "Индуктивность" : "Начальный ток";
    case ELM_VOLTAGE_DC:
        return (i == 0) ? "Напряжение" : "Смещение";
    case ELM_VOLTAGE_SINE:
        if (i == 0) return "Амплитуда";
        if (i == 1) return "Частота";
        return "Фаза";
    case ELM_TRANSISTOR:
        return "Коэффициент усиления (beta)";
    default:
        return "";
    }
}

const char *elm_param_unit(CircuitElm *e, int i)
{
    switch (e->type) {
    case ELM_RESISTOR:     return "Ом";
    case ELM_CAPACITOR:    return (i == 0) ? "Ф" : "В";
    case ELM_INDUCTOR:     return (i == 0) ? "Гн" : "А";
    case ELM_VOLTAGE_DC:   return "В";
    case ELM_VOLTAGE_SINE:
        if (i == 0) return "В";
        if (i == 1) return "Гц";
        return "рад";
    case ELM_TRANSISTOR:   return "";
    default:               return "";
    }
}

const char *elm_type_name(int type)
{
    switch (type) {
    case ELM_RESISTOR:     return "Резистор";
    case ELM_WIRE:         return "Провод";
    case ELM_GROUND:       return "Земля";
    case ELM_VOLTAGE_DC:   return "Источник DC";
    case ELM_VOLTAGE_SINE: return "Источник синуса";
    case ELM_CAPACITOR:    return "Конденсатор";
    case ELM_INDUCTOR:     return "Катушка";
    case ELM_SWITCH:       return "Выключатель";
    case ELM_DIODE:        return "Диод";
    case ELM_TRANSISTOR:   return "Транзистор";
    default:               return "Элемент";
    }
}

double elm_param_get(CircuitElm *e, int i)
{
    switch (e->type) {
    case ELM_RESISTOR:   return e->params[0];
    case ELM_CAPACITOR:  return (i == 0) ? e->params[0] : e->params[1];
    case ELM_INDUCTOR:   return (i == 0) ? e->params[0] : e->params[1];
    case ELM_VOLTAGE_DC: return (i == 0) ? e->params[2] : e->params[3];
    case ELM_VOLTAGE_SINE:
        if (i == 0) return e->params[2];
        if (i == 1) return e->params[1];
        return e->params[4];
    case ELM_TRANSISTOR: return e->params[0];
    default:             return 0;
    }
}

void elm_param_set(CircuitElm *e, int i, double v)
{
    switch (e->type) {
    case ELM_RESISTOR:
        e->params[0] = (v <= 0) ? 1e-9 : v;
        break;
    case ELM_CAPACITOR:
        if (i == 0) e->params[0] = (v > 0) ? v : 1e-12;
        else        e->params[1] = v;
        break;
    case ELM_INDUCTOR:
        if (i == 0) e->params[0] = (v > 0) ? v : 1e-9;
        else        e->params[1] = v;
        break;
    case ELM_VOLTAGE_DC:
        if (i == 0) e->params[2] = v;
        else        e->params[3] = v;
        break;
    case ELM_VOLTAGE_SINE:
        if (i == 0)      e->params[2] = v;
        else if (i == 1) e->params[1] = (v > 0) ? v : 1.0;
        else             e->params[4] = v;
        break;
    case ELM_TRANSISTOR:
        e->params[0] = (v > 0) ? v : 1.0;
        break;
    default:
        break;
    }
}
