/*
 * render/scene.h — отрисовка схемы (сетка + элементы).
 *
 * Модуль ОС-независим: работает через абстракцию Gfx. Используется
 * как UI (реальный экран), так и потенциальным экспортом в изображение.
 */
#ifndef CV_SCENE_H
#define CV_SCENE_H

#include "core/gfx.h"
#include "core/sim.h"

/* Параметры отображения сцены. */
typedef struct SceneView {
    double scale;       /* масштаб */
    int    originX;     /* сдвиг по X (пиксели) */
    int    originY;     /* сдвиг по Y (пиксели) */
    int    gridStep;    /* шаг сетки в единицах схемы */
    int    showGrid;    /* рисовать сетку */
    int    showValues;  /* рисовать значения */
} SceneView;

/* Нарисовать сетку в прямоугольнике [x0,y0]-[x1,y1] (в мировых координатах). */
void scene_draw_grid(Gfx *g, const SceneView *view, int x0, int y0, int x1, int y1);

/* Нарисовать все элементы схемы. */
void scene_draw_circuit(Gfx *g, CircuitSim *sim, const SceneView *view);

/* Нарисовать один элемент. */
void scene_draw_elm(Gfx *g, CircuitElm *e, const SceneView *view);

#endif /* CV_SCENE_H */
