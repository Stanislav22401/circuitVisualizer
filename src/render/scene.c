/*
 * render/scene.c — отрисовка сетки и элементов схемы через Gfx.
 */
#include "render/scene.h"

void scene_draw_grid(Gfx *g, const SceneView *view, int x0, int y0, int x1, int y1)
{
    if (!view->showGrid || view->gridStep <= 0)
        return;

    int step = view->gridStep;
    g->setColor(g, GFX_GRID);
    g->setLineWidth(g, 1.0);

    /* Вертикальные линии. */
    int startX = (x0 / step) * step;
    for (int x = startX; x <= x1; x += step)
        g->drawLine(g, x, y0, x, y1);

    /* Горизонтальные линии. */
    int startY = (y0 / step) * step;
    for (int y = startY; y <= y1; y += step)
        g->drawLine(g, x0, y, x1, y);
}

void scene_draw_elm(Gfx *g, CircuitElm *e, const SceneView *view)
{
    (void)view;
    if (e->draw)
        e->draw(e, g);
}

/* Нарисовать подпись значения у элемента. */
static void draw_value_label(Gfx *g, CircuitElm *e)
{
    char text[64];
    elm_value_text(e, text, sizeof(text));
    if (text[0] == '\0')
        return;

    /* Позиция — над серединой элемента. */
    int mx = (e->point1.x + e->point2.x) / 2;
    int my = (e->point1.y + e->point2.y) / 2;

    g->setColor(g, GFX_BLACK);
    g->setFont(g, 11, 0);
    int w = g->textWidth(g, text);
    /* Фон под текстом. */
    g->setColor(g, GFX_WHITE);
    g->fillRect(g, mx - w / 2 - 2, my - 18, w + 4, 14);
    g->setColor(g, GFX_BLACK);
    g->drawString(g, text, mx - w / 2, my - 8);
}

void scene_draw_circuit(Gfx *g, CircuitSim *sim, const SceneView *view)
{
    for (int i = 0; i < sim->elmCount; i++)
        scene_draw_elm(g, sim->elms[i], view);

    if (view->showValues) {
        for (int i = 0; i < sim->elmCount; i++)
            draw_value_label(g, sim->elms[i]);
    }
}
