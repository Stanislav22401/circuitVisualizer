/*
 * core/gfx.h — абстракция рисования (аналог Graphics.java).
 *
 * Это ОС-независимый интерфейс: структура Gfx содержит указатели на
 * функции рисования, которые заполняет конкретный бэкенд (GDI — в
 * render/gfx_gdi.c). Благодаря этому элементы схемы (core/elements)
 * могут рисовать себя, не зная про Win32.
 *
 * Координаты, передаваемые элементами, — «мировые» (в единицах схемы).
 * Бэкенд применяет масштаб и сдвиг (zoom/pan) при выводе на экран.
 */
#ifndef CV_GFX_H
#define CV_GFX_H

#include <stddef.h>

/* Цвет в формате 0xRRGGBB. */
typedef unsigned int GfxColor;

typedef struct Gfx Gfx;

struct Gfx {
    void *ctx;              /* контекст бэкенда (например, HDC) */

    /* Преобразование «мир -> экран». */
    double scale;           /* масштаб (1.0 = 100%) */
    int    originX, originY;/* сдвиг в пикселях */

    /* Текущее состояние рисования. */
    GfxColor color;
    double   lineWidth;
    int      fontSize;
    int      bold;

    /* Режимы отображения. */
    int      showDots;       /* рисовать анимацию тока */
    int      colorByCurrent; /* цвет проводников по току (иначе по напряжению) */

    /* Примитивы (координаты — мировые). */
    void (*setColor)(Gfx *g, GfxColor c);
    void (*setLineWidth)(Gfx *g, double w);
    void (*setFont)(Gfx *g, int size, int bold);

    void (*drawLine)(Gfx *g, int x1, int y1, int x2, int y2);
    void (*drawRect)(Gfx *g, int x, int y, int w, int h);
    void (*fillRect)(Gfx *g, int x, int y, int w, int h);
    void (*drawOval)(Gfx *g, int x, int y, int w, int h);
    void (*fillOval)(Gfx *g, int x, int y, int w, int h);
    void (*drawPolyline)(Gfx *g, const int *xs, const int *ys, int n);
    void (*fillPolygon)(Gfx *g, const int *xs, const int *ys, int n);
    void (*drawString)(Gfx *g, const char *s, int x, int y);
    int  (*textWidth)(Gfx *g, const char *s);

    /* Сохранение/восстановление состояния (цвет, толщина, шрифт). */
    void (*save)(Gfx *g);
    void (*restore)(Gfx *g);

    /* Закладка для стека состояний (используется бэкендом). */
    void *savedState;
};

/* Цвета интерфейса (совместимы с палитрой оригинала). */
#define GFX_BLACK        0x000000u
#define GFX_WHITE        0xFFFFFFu
#define GFX_GRAY         0x808080u
#define GFX_LIGHT_GRAY   0xC0C0C0u
#define GFX_GREEN        0x00FF00u
#define GFX_RED          0xFF0000u
#define GFX_SELECT       0x00FFFFu
#define GFX_GRID         0xE0E0E0u
#define GFX_BACKGROUND   0xFFFFFFu

/* Вспомогательное: «толстая» линия (как drawThickLine в оригинале). */
void gfx_draw_thick_line(Gfx *g, int x1, int y1, int x2, int y2);

#endif /* CV_GFX_H */
