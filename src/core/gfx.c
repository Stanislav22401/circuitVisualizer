/*
 * core/gfx.c — общие помощники графического слоя (независимо от ОС).
 */
#include "gfx.h"

void gfx_draw_thick_line(Gfx *g, int x1, int y1, int x2, int y2)
{
    g->setLineWidth(g, 3.0);
    g->drawLine(g, x1, y1, x2, y2);
    g->setLineWidth(g, 1.0);
}
