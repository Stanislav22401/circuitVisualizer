/*
 * tests/test_scope.c — тесты модели осциллографа.
 *
 * Проверяет кольцевой буфер, добавление/удаление каналов, отсоединение
 * элементов, диапазон и автомасштаб.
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
    check_true("остался каналы тока", s->ch[0].signal == SCOPE_CURRENT);

    scope_remove_channel(s, 5);   /* неверный индекс — без изменений */
    check_true("неверный индекс игнорируется", s->channelCount == 1);

    scope_destroy(s);
    elm_destroy(e);
}

/* Выборки записываются в буфер. */
static void test_sampling(void)
{
    printf("Осциллограф: выборки\n");
    Scope *s = scope_create();
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    e->volts[0] = 5.0;
    e->volts[1] = 1.0;
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    scope_sample(s);
    check_near("напряжение = 4В", scope_get(s, 0, 0), 4.0, 1e-9);

    e->volts[0] = 2.0;
    scope_sample(s);
    check_near("свежее значение", scope_get(s, 0, 0), 1.0, 1e-9);
    check_near("предыдущее значение", scope_get(s, 0, 1), 4.0, 1e-9);

    check_true("счётчик выборок", s->sampleCount == 2);

    scope_clear(s);
    check_true("после очистки буфер пуст", s->ch[0].count == 0);

    scope_destroy(s);
    elm_destroy(e);
}

/* Кольцевой буфер перезаписывается. */
static void test_ring(void)
{
    printf("Осциллограф: кольцевой буфер\n");
    Scope *s = scope_create();
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    /* Записываем больше, чем вмещает буфер. */
    for (int i = 0; i < SCOPE_BUF_SIZE + 10; i++) {
        e->volts[0] = (double)i;
        scope_sample(s);
    }
    check_true("буфер не превышает размер",
               s->ch[0].count == SCOPE_BUF_SIZE);
    /* Свежее значение — последнее записанное. */
    check_near("свежее значение", scope_get(s, 0, 0),
               (double)(SCOPE_BUF_SIZE + 9), 1e-9);

    scope_destroy(s);
    elm_destroy(e);
}

/* Диапазон по последним выборкам. */
static void test_range(void)
{
    printf("Осциллограф: диапазон\n");
    Scope *s = scope_create();
    CircuitElm *e = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    scope_add_channel(s, e, SCOPE_VOLTAGE);

    double vals[] = { 1.0, -3.0, 7.0, 2.0 };
    for (int i = 0; i < 4; i++) {
        e->volts[0] = vals[i];
        scope_sample(s);
    }
    double mn, mx;
    scope_range(s, 0, 4, &mn, &mx);
    check_near("минимум", mn, -3.0, 1e-9);
    check_near("максимум", mx, 7.0, 1e-9);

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
    test_ring();
    printf("\n");
    test_range();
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
