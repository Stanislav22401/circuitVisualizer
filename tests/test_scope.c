/*
 * tests/test_scope.c — тесты модели осциллографа.
 *
 * Проверяет каналы, запись точек «по времени» с min/max, диапазон,
 * диапазон времени (timeRange) и отсоединение элементов.
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "core/sim.h"
#include "core/scope.h"
#include "core/elements/elements.h"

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

static void check_near(const char *name, double got, double want, double tol)
{
    if (fabs(got - want) <= tol)
        printf("  [ OK ] %-28s got=%.6g want=%.6g\n", name, got, want);
    else {
        printf("  [FAIL] %-28s got=%.6g want=%.6g\n", name, got, want);
        g_failures++;
    }
}

/* Добавление каналов и пределы. */
static void test_channels(void)
{
    printf("Осциллограф: каналы\n");
    Scope *s = scope_create();
    check_true("пустой осциллограф", s->channelCount == 0);

    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    int a = scope_add_channel(s, e, SCOPE_VOLTAGE);
    check_true("канал 1 добавлен", a == 0);
    int b = scope_add_channel(s, e, SCOPE_CURRENT);
    check_true("канал 2 добавлен", b == 1);
    check_true("каналов 2", s->channelCount == 2);

    scope_remove_channel(s, 0);
    check_true("после удаления 1 канал", s->channelCount == 1);
    check_true("остался канал тока", s->ch[0].signal == SCOPE_CURRENT);

    scope_remove_channel(s, 5);   /* неверный индекс — без изменений */
    check_true("неверный индекс игнорируется", s->channelCount == 1);

    scope_destroy(s);
    elm_destroy(e);
}

/* Запись точек «по времени»: одна точка на интервал maxTimeStep*speed. */
static void test_sampling(void)
{
    printf("Осциллограф: выборки по времени\n");
    CircuitSim *sim = sim_create();
    Scope *s = scope_create();
    scope_attach_sim(s, sim);

    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    sim_add_elm(sim, e);
    e->volts[0] = 4.0; e->volts[1] = 0.0;
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    /* Нулевое время: первая точка. */
    scope_sample(s);
    check_true("одна точка записана", scope_point_count(s, 0) == 1);

    /* Шаг меньше интервала — новая точка не создаётся, но min/max копятся. */
    double dt = scope_time_range(s) / s->viewPoints;
    e->volts[0] = 8.0;
    sim->t = dt * 0.5;
    scope_sample(s);
    check_true("промежуточный шаг не создаёт точку",
               scope_point_count(s, 0) == 1);
    {
        double t, lo, hi;
        scope_point(s, 0, 0, &t, &lo, &hi);
        check_near("max накоплен", hi, 8.0, 1e-9);
    }

    /* Прошёл полный интервал — новая точка. */
    sim->t = dt * 1.0;
    e->volts[0] = 2.0;
    scope_sample(s);
    check_true("следующий интервал создаёт точку",
               scope_point_count(s, 0) == 2);

    scope_destroy(s);
    sim_destroy(sim);
}

/* Буфер расширяется при переполнении и не теряет свежую точку. */
static void test_grow(void)
{
    printf("Осциллограф: рост буфера\n");
    CircuitSim *sim = sim_create();
    Scope *s = scope_create();
    scope_attach_sim(s, sim);
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    sim_add_elm(sim, e);
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    int cap0 = s->cap;
    double dt = scope_time_range(s) / s->viewPoints;
    for (int i = 0; i < cap0 + 50; i++) {
        sim->t = i * dt;
        e->volts[0] = (double)i;
        scope_sample(s);
    }
    check_true("буфер вырос", s->cap > cap0);
    check_true("точек не больше ёмкости", scope_point_count(s, 0) <= s->cap);
    {
        double t, lo, hi;
        scope_point(s, 0, 0, &t, &lo, &hi);
        check_near("свежая точка — последняя", hi, (double)(cap0 + 49), 1e-9);
    }

    scope_destroy(s);
    sim_destroy(sim);
}

/* Диапазон по последним точкам. */
static void test_range(void)
{
    printf("Осциллограф: диапазон\n");
    CircuitSim *sim = sim_create();
    Scope *s = scope_create();
    scope_attach_sim(s, sim);
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    sim_add_elm(sim, e);
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    double vals[] = { 1.0, -3.0, 7.0, 2.0 };
    double dt = scope_time_range(s) / s->viewPoints;
    for (int i = 0; i < 4; i++) {
        sim->t = i * dt;
        e->volts[0] = vals[i];
        scope_sample(s);
    }
    double mn, mx;
    scope_range(s, 0, 4, &mn, &mx);
    check_near("минимум", mn, -3.0, 1e-9);
    check_near("максимум", mx, 7.0, 1e-9);

    scope_destroy(s);
    sim_destroy(sim);
}

/* Диапазон времени (timeRange) очищает данные. */
static void test_time_range(void)
{
    printf("Осциллограф: диапазон времени\n");
    CircuitSim *sim = sim_create();
    Scope *s = scope_create();
    scope_attach_sim(s, sim);
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    sim_add_elm(sim, e);
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    double dt = scope_time_range(s) / s->viewPoints;
    for (int i = 0; i < 5; i++) { sim->t = i * dt; scope_sample(s); }
    check_true("есть точки", scope_point_count(s, 0) > 0);

    scope_set_time_range(s, 0.1);
    check_near("диапазон изменён", scope_time_range(s), 0.1, 1e-12);
    check_true("данные очищены", scope_point_count(s, 0) == 0);

    scope_set_time_range(s, -1);   /* игнорируется */
    check_near("отрицательный диапазон отклонён",
               scope_time_range(s), 0.1, 1e-12);

    scope_destroy(s);
    sim_destroy(sim);
}

/* Видимость канала и цена деления (ручные настройки). */
static void test_visible_and_scale(void)
{
    printf("Осциллограф: видимость и ед/дел\n");
    Scope *s = scope_create();
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    int c = scope_add_channel(s, e, SCOPE_VOLTAGE);
    check_true("канал видим по умолчанию", scope_channel_visible(s, c) == 1);
    scope_set_channel_visible(s, c, 0);
    check_true("канал скрыт", scope_channel_visible(s, c) == 0);

    check_near("ед/дел по умолчанию = 5", scope_units_per_div(s), 5.0, 1e-12);
    scope_set_units_per_div(s, 2.5);
    check_near("ед/дел изменён", scope_units_per_div(s), 2.5, 1e-12);
    scope_set_units_per_div(s, -1);   /* игнорируется */
    check_near("отрицательное ед/дел отклонено",
               scope_units_per_div(s), 2.5, 1e-12);

    scope_destroy(s);
    elm_destroy(e);
}

/* Отсоединение удалённого элемента. */
static void test_detach(void)
{
    printf("Осциллограф: отсоединение элемента\n");
    Scope *s = scope_create();
    CircuitElm *e1 = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    CircuitElm *e2 = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    scope_add_channel(s, e1, SCOPE_VOLTAGE);
    scope_add_channel(s, e2, SCOPE_CURRENT);
    scope_add_channel(s, e1, SCOPE_CURRENT);
    check_true("каналов 3", s->channelCount == 3);

    scope_detach_elm(s, e1);
    check_true("после отсоединения e1 — 1 канал", s->channelCount == 1);
    check_true("остался канал e2", s->ch[0].elm == e2);

    scope_destroy(s);
    elm_destroy(e1);
    elm_destroy(e2);
}

int main(void)
{
    printf("=== Тесты осциллографа ===\n\n");
    test_channels();
    printf("\n");
    test_sampling();
    printf("\n");
    test_grow();
    printf("\n");
    test_range();
    printf("\n");
    test_time_range();
    printf("\n");
    test_visible_and_scale();
    printf("\n");
    test_detach();
    printf("\n");

    if (g_failures == 0) {
        printf("ВСЕ ТЕСТЫ ОСЦИЛЛОГРАФА ПРОЙДЕНЫ.\n");
        return 0;
    }
    printf("ПРОВАЛЕНО ТЕСТОВ: %d\n", g_failures);
    return 1;
}
