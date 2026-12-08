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

void scene_draw_circuit(Gfx *g, CircuitSim *sim, const SceneView *view)
{
    for (int i = 0; i < sim->elmCount; i++)
        scene_draw_elm(g, sim->elms[i], view);
}
