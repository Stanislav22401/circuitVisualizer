/*
 * core/elements/wire.c — провод.
 *
 * В оригинале провод не стампится в матрицу: он объединяет свои два узла
 * в один (см. analyze_circuit, union-find по типу ELM_WIRE). Здесь провод
 * поэтому не имеет stamp/doStep, а его ток вычисляется ядром отдельно.
 */
#include <stdlib.h>

#include "elements.h"
#include "../sim.h"

static void wire_set_points(CircuitElm *e)
{
    elm_base_set_points(e);
    elm_set_bbox(e, 3);
}

static void wire_calc_current(CircuitElm *e)
{
    /* Ток провода определяется ядром через соседние элементы; здесь
     * значение по умолчанию. */
    (void)e;
}

static void wire_destroy(CircuitElm *e)
{
    free(e->params);
    free(e);
}

static void wire_dump(CircuitElm *e, char *buf, size_t n)
{
    snprintf(buf, n, "w %d %d %d %d %d",
             e->x, e->y, e->x2, e->y2, e->flags);
}

CircuitElm *wire_create(int x, int y, int x2, int y2)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    if (!e)
        return NULL;

    e->type = ELM_WIRE;
    e->x = x;  e->y = y;
    e->x2 = x2; e->y2 = y2;
    e->voltSource = -1;
    e->nodes[0] = e->nodes[1] = -1;

    e->setPoints = wire_set_points;
    e->calculateCurrent = wire_calc_current;
    e->getPostCount = elm_default_post_count;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->dump = wire_dump;
    e->destroy = wire_destroy;

    wire_set_points(e);
    return e;
}
