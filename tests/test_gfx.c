/*
 * tests/test_gfx.c — тесты графического слоя через mock-бэкенд Gfx.
 *
 * Не требует Win32: подменяет примитивы Gfx счётчиками вызовов и
 * проверяет, что сцена рисует сетку и все элементы, а цвет по
 * напряжению меняется корректно.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "core/gfx.h"
#include "core/sim.h"
#include "core/elements/elements.h"
#include "render/scene.h"

static int g_failures = 0;

static void check_true(const char *name, int cond)
{
    if (cond) {
        printf("  [ OK ] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        g_failures++;
    }
}

/* Mock-бэкенд: считает вызовы. */
typedef struct MockStats {
    int setColor, drawLine, drawPolyline, fillPolygon, fillOval, drawOval, drawString;
    int save, restore;
} MockStats;

static MockStats g_stats;

static void m_setColor(Gfx *g, GfxColor c) { (void)g; (void)c; g_stats.setColor++; }
static void m_setLineWidth(Gfx *g, double w) { (void)g; (void)w; }
static void m_setFont(Gfx *g, int s, int b) { (void)g; (void)s; (void)b; }
static void m_drawLine(Gfx *g, int x1, int y1, int x2, int y2) {
    (void)g; (void)x1; (void)y1; (void)x2; (void)y2; g_stats.drawLine++;
}
static void m_drawRect(Gfx *g, int x, int y, int w, int h) { (void)g;(void)x;(void)y;(void)w;(void)h; }
static void m_fillRect(Gfx *g, int x, int y, int w, int h) { (void)g;(void)x;(void)y;(void)w;(void)h; }
static void m_drawOval(Gfx *g, int x, int y, int w, int h) { (void)g;(void)x;(void)y;(void)w;(void)h; g_stats.drawOval++; }
static void m_fillOval(Gfx *g, int x, int y, int w, int h) { (void)g;(void)x;(void)y;(void)w;(void)h; g_stats.fillOval++; }
static void m_drawPolyline(Gfx *g, const int *xs, const int *ys, int n) {
    (void)g; (void)xs; (void)ys; (void)n; g_stats.drawPolyline++;
}
static void m_fillPolygon(Gfx *g, const int *xs, const int *ys, int n) {
    (void)g; (void)xs; (void)ys; (void)n; g_stats.fillPolygon++;
}
static void m_drawString(Gfx *g, const char *s, int x, int y) {
    (void)g; (void)s; (void)x; (void)y; g_stats.drawString++;
}
static int m_textWidth(Gfx *g, const char *s) { (void)g; (void)s; return 0; }
static void m_save(Gfx *g) { (void)g; g_stats.save++; }
static void m_restore(Gfx *g) { (void)g; g_stats.restore++; }

static Gfx *make_mock_gfx(void)
{
    Gfx *g = (Gfx *)calloc(1, sizeof(Gfx));
    g->setColor = m_setColor;
    g->setLineWidth = m_setLineWidth;
    g->setFont = m_setFont;
    g->drawLine = m_drawLine;
    g->drawRect = m_drawRect;
    g->fillRect = m_fillRect;
    g->drawOval = m_drawOval;
    g->fillOval = m_fillOval;
    g->drawPolyline = m_drawPolyline;
    g->fillPolygon = m_fillPolygon;
    g->drawString = m_drawString;
    g->textWidth = m_textWidth;
    g->save = m_save;
    g->restore = m_restore;
    return g;
}

static void reset_stats(void)
{
    g_stats = (MockStats){0};
}

/* Тест 1: цвет по напряжению. */
static void test_voltage_color(void)
{
    printf("Gfx: цвет по напряжению\n");

    GfxColor zero = elm_voltage_color(0.0);
    GfxColor pos = elm_voltage_color(5.0);
    GfxColor neg = elm_voltage_color(-5.0);

    /* При 0 — серый (r≈g≈b). */
    int r0 = (zero >> 16) & 0xFF, g0 = (zero >> 8) & 0xFF, b0 = zero & 0xFF;
    check_true("0В — серый", abs(r0 - g0) < 4 && abs(g0 - b0) < 4);

    /* При +5В — зелёный доминирует. */
    int gp = (pos >> 8) & 0xFF, rp = (pos >> 16) & 0xFF;
    check_true("+5В — зелёный", gp > rp && gp > 200);

    /* При -5В — красный доминирует. */
    int rn = (neg >> 16) & 0xFF, gn = (neg >> 8) & 0xFF;
    check_true("-5В — красный", rn > gn && rn > 200);
}

/* Тест 2: сетка рисуется. */
static void test_grid(void)
{
    printf("Gfx: отрисовка сетки\n");
    reset_stats();

    Gfx *g = make_mock_gfx();
    SceneView view = { 1.0, 0, 0, 16, 1, 1 };
    scene_draw_grid(g, &view, 0, 0, 160, 160);

    /* Должны быть и вертикальные, и горизонтальные линии. */
    check_true("нарисованы линии сетки", g_stats.drawLine > 10);
    free(g);
}

/* Тест 3: сетка выключена — ничего не рисуется. */
static void test_grid_off(void)
{
    printf("Gfx: сетка выключена\n");
    reset_stats();

    Gfx *g = make_mock_gfx();
    SceneView view = { 1.0, 0, 0, 16, 0, 1 };
    scene_draw_grid(g, &view, 0, 0, 160, 160);

    check_true("линии не рисуются", g_stats.drawLine == 0);
    free(g);
}

/* Тест 4: схема из разных элементов рисуется. */
static void test_circuit_draw(void)
{
    printf("Gfx: отрисовка схемы\n");
    reset_stats();

    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(100, 200, 100, 200));
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 100, 100, 100, 200));
    sim_add_elm(sim, elm_create(ELM_CAPACITOR, 200, 100, 200, 200));
    sim_add_elm(sim, elm_create(ELM_DIODE, 300, 100, 300, 200));
    sim_add_elm(sim, elm_create(ELM_INDUCTOR, 400, 100, 400, 200));
    sim_add_elm(sim, elm_create(ELM_VOLTAGE_SINE, 500, 100, 500, 200));

    Gfx *g = make_mock_gfx();
    SceneView view = { 1.0, 0, 0, 16, 0, 1 };
    scene_draw_circuit(g, sim, &view);

    /* Каждый элемент рисует выводы (fillOval), значит вызовов много. */
    check_true("нарисованы выводы", g_stats.fillOval > 0);
    check_true("нарисованы примитивы", g_stats.drawLine + g_stats.drawPolyline +
                                       g_stats.fillPolygon + g_stats.drawOval > 0);
    check_true("установлен цвет", g_stats.setColor > 0);

    free(g);
    sim_destroy(sim);
}

/* Тест 5: цвет по току. */
static void test_current_color(void)
{
    printf("Gfx: цвет по току\n");

    GfxColor pos = elm_current_color(0.01);
    GfxColor neg = elm_current_color(-0.01);

    /* При +токе — голубой (g и b высокие). */
    int gp = (pos >> 8) & 0xFF, bp = pos & 0xFF;
    check_true("+ток — голубой", gp > 200 && bp > 200);

    /* При -токе — фиолетовый (r и b высокие). */
    int rn = (neg >> 16) & 0xFF, bn = neg & 0xFF;
    check_true("-ток — фиолетовый", rn > 200 && bn > 200);
}

/* Тест 6: анимация тока обновляет фазу. */
static void test_dot_animation(void)
{
    printf("Gfx: анимация тока\n");

    CircuitElm *e = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    e->current = 0.001;
    e->curcount = 0;

    elm_update_dot_count(e, 1);
    check_true("фаза изменилась при работе", e->curcount != 0);

    double before = e->curcount;
    elm_update_dot_count(e, 0);
    check_true("фаза не меняется при остановке", e->curcount == before);

    /* Большой ток — маркер «слишком быстро». */
    e->current = 100.0;
    elm_update_dot_count(e, 1);
    check_true("большой ток помечен", e->curcount == 100.0);

    elm_destroy(e);
}

/* Тест 7: подписи значений. */
static void test_value_text(void)
{
    printf("Gfx: подписи значений\n");

    CircuitElm *r = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    r->params[0] = 4700.0;
    char buf[64];
    elm_value_text(r, buf, sizeof(buf));
    check_true("резистор: 4.7k", strstr(buf, "4.7") != NULL && strstr(buf, "k") != NULL);
    elm_destroy(r);

    CircuitElm *c = elm_create(ELM_CAPACITOR, 0, 0, 32, 0);
    c->params[0] = 1e-6;
    elm_value_text(c, buf, sizeof(buf));
    check_true("конденсатор: 1µF", strstr(buf, "1") != NULL && strstr(buf, "F") != NULL);
    elm_destroy(c);

    /* Провод не имеет значения. */
    CircuitElm *w = elm_create(ELM_WIRE, 0, 0, 32, 0);
    elm_value_text(w, buf, sizeof(buf));
    check_true("провод без подписи", buf[0] == '\0');
    elm_destroy(w);
}

int main(void)
{
    printf("=== Тесты графического слоя ===\n\n");
    test_voltage_color();
    printf("\n");
    test_grid();
    printf("\n");
    test_grid_off();
    printf("\n");
    test_circuit_draw();
    printf("\n");
    test_current_color();
    printf("\n");
    test_dot_animation();
    printf("\n");
    test_value_text();
    printf("\n");

    if (g_failures == 0) {
        printf("ВСЕ ТЕСТЫ ГРАФИКИ ПРОЙДЕНЫ.\n");
        return 0;
    }
    printf("ПРОВАЛЕНО ТЕСТОВ: %d\n", g_failures);
    return 1;
}
