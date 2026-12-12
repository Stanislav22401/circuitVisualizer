/*
 * tests/test_core.c — автономные тесты численного ядра.
 *
 * Собирается и запускается на хосте (нативно), не требует Win32.
 * Проверяет:
 *   1. LU-разложение и решение систем A*x=b с известным ответом.
 *   2. Расчёт простой схемы (делитель напряжения) через ядро MNA.
 *
 * Возвращает 0, если все тесты прошли; ненулевое число — код ошибки.
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "sim.h"
#include "elements/elements.h"

static int g_failures = 0;

static void check(const char *name, double got, double want, double tol)
{
    double diff = fabs(got - want);
    if (diff <= tol) {
        printf("  [ OK ] %-28s got=%.10g want=%.10g\n", name, got, want);
    } else {
        printf("  [FAIL] %-28s got=%.10g want=%.10g (diff=%.3g)\n",
               name, got, want, diff);
        g_failures++;
    }
}

static void check_true(const char *name, int cond)
{
    if (cond) {
        printf("  [ OK ] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        g_failures++;
    }
}

/* ------------------------------------------------------------------ */
/* Тесты LU                                                            */
/* ------------------------------------------------------------------ */

static double **mat_from(double *vals, int n)
{
    double **m = (double **)malloc((size_t)n * sizeof(double *));
    for (int i = 0; i < n; i++) {
        m[i] = (double *)malloc((size_t)n * sizeof(double));
        for (int j = 0; j < n; j++)
            m[i][j] = vals[i * n + j];
    }
    return m;
}

static void mat_free(double **m, int n)
{
    for (int i = 0; i < n; i++)
        free(m[i]);
    free(m);
}

static void test_lu_2x2(void)
{
    printf("LU: система 2x2\n");
    /* 2x + 3y = 8 ; 5x + 4y = 13  ->  x=1, y=2 */
    double vals[] = { 2, 3, 5, 4 };
    double **a = mat_from(vals, 2);
    int ipvt[2];
    double b[2] = { 8, 13 };
    int ok = lu_factor(a, 2, ipvt);
    check_true("lu_factor успех", ok);
    lu_solve(a, 2, ipvt, b);
    check("x", b[0], 1.0, 1e-9);
    check("y", b[1], 2.0, 1e-9);
    mat_free(a, 2);
}

static void test_lu_3x3(void)
{
    printf("LU: система 3x3\n");
    /* 3x + 2y - z = 1 ; 2x - 2y + 4z = -2 ; -x + 0.5y - z = 0
       решение: x=1, y=-2, z=-2 */
    double vals[] = {
        3,  2,  -1,
        2, -2,   4,
       -1,  0.5, -1
    };
    double **a = mat_from(vals, 3);
    int ipvt[3];
    double b[3] = { 1, -2, 0 };
    int ok = lu_factor(a, 3, ipvt);
    check_true("lu_factor успех", ok);
    lu_solve(a, 3, ipvt, b);
    check("x", b[0], 1.0, 1e-9);
    check("y", b[1], -2.0, 1e-9);
    check("z", b[2], -2.0, 1e-9);
    mat_free(a, 3);
}

static void test_lu_singular(void)
{
    printf("LU: вырожденная матрица\n");
    double vals[] = { 1, 2, 2, 4 };   /* строки линейно зависимы */
    double **a = mat_from(vals, 2);
    int ipvt[2];
    int ok = lu_factor(a, 2, ipvt);
    check_true("lu_factor обнаружил вырожденность", !ok);
    mat_free(a, 2);
}

/* ------------------------------------------------------------------ */
/* Тестовые элементы (минимальные, только для проверки ядра)          */
/* ------------------------------------------------------------------ */

static void elm_noop_destroy(CircuitElm *e) { free(e->params); free(e); }

/* Резистор между двумя выводами. */
static void resistor_stamp(CircuitElm *e, CircuitSim *sim)
{
    stamp_resistor(sim, e->nodes[0], e->nodes[1], e->params[0]);
}

static void resistor_calc_current(CircuitElm *e)
{
    e->current = (e->volts[0] - e->volts[1]) / e->params[0];
}

static CircuitElm *make_resistor(int x1, int y1, int x2, int y2, double r)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    e->type = ELM_RESISTOR;
    e->x = x1; e->y = y1;
    e->x2 = x2; e->y2 = y2;
    e->nodes[0] = e->nodes[1] = -1;
    e->voltSource = -1;
    e->params = (double *)malloc(sizeof(double));
    e->params[0] = r;
    e->stamp = resistor_stamp;
    e->calculateCurrent = resistor_calc_current;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->getPostCount = elm_default_post_count;
    e->destroy = elm_noop_destroy;
    elm_base_set_points(e);
    elm_set_bbox(e, 6);
    return e;
}

/* Источник постоянного напряжения между двумя выводами. */
static void vsrc_stamp(CircuitElm *e, CircuitSim *sim)
{
    stamp_voltage_source(sim, e->nodes[0], e->nodes[1], e->voltSource, e->params[0]);
}

static int vsrc_vs_count(CircuitElm *e) { (void)e; return 1; }

static void vsrc_set_vs(CircuitElm *e, int n, int vs)
{
    (void)n;
    e->voltSource = vs;
}

static CircuitElm *make_vsource(int x1, int y1, int x2, int y2, double v)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    e->type = ELM_VOLTAGE_DC;
    e->x = x1; e->y = y1;
    e->x2 = x2; e->y2 = y2;
    e->nodes[0] = e->nodes[1] = -1;
    e->voltSource = -1;
    e->params = (double *)malloc(sizeof(double));
    e->params[0] = v;
    e->stamp = vsrc_stamp;
    e->getVoltageSourceCount = vsrc_vs_count;
    e->setVoltageSource = vsrc_set_vs;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->getPostCount = elm_default_post_count;
    e->destroy = elm_noop_destroy;
    elm_base_set_points(e);
    elm_set_bbox(e, 6);
    return e;
}

/* Земля. */
static CircuitElm *make_ground(int x, int y)
{
    CircuitElm *e = (CircuitElm *)calloc(1, sizeof(CircuitElm));
    e->type = ELM_GROUND;
    e->x = x; e->y = y;
    e->x2 = x; e->y2 = y;
    e->nodes[0] = -1;
    e->voltSource = -1;
    e->setNodeVoltage = elm_default_set_node_voltage;
    e->destroy = elm_noop_destroy;
    elm_base_set_points(e);
    elm_set_bbox(e, 6);
    return e;
}

/* ------------------------------------------------------------------ */
/* Тест схемы: делитель напряжения                                     */
/* ------------------------------------------------------------------ */

static void test_voltage_divider(void)
{
    printf("Схема: делитель напряжения (10В, R1=1к, R2=1к)\n");

    CircuitSim *sim = sim_create();

    /*
     * Узел A (10В) --- R1 --- Узел B --- R2 --- Земля
     * Ожидаем VB = 5В.
     *
     * Соглашение источника: stampVoltageSource(n1,n2) задаёт V(n2)-V(n1)=v,
     * «плюс» — на выводе 1 (post1). Поэтому положительный вывод (A) — post1.
     *
     *   Земля(30,10) --- V(+ на A) ; (10,10) --- R1 --- (20,10) --- R2 --- (30,10)
     */
    sim_add_elm(sim, make_ground(30, 10));
    sim_add_elm(sim, make_resistor(20, 10, 30, 10, 1000.0)); /* R2 */
    sim_add_elm(sim, make_resistor(10, 10, 20, 10, 1000.0)); /* R1 */
    sim_add_elm(sim, make_vsource(30, 10, 10, 10, 10.0));    /* V: + на A(10,10) */

    analyze_circuit(sim);
    int rc = stamp_circuit(sim);
    check_true("stamp_circuit успех", rc == 0);

    rc = run_circuit(sim);
    check_true("run_circuit успех", rc == 0);

    /* Узел B — между R1 и R2. Найдём его по выводу R1[1]. */
    CircuitElm *r1 = sim->elms[2];
    int nodeB = r1->nodes[1];
    double vb = sim_node_voltage(sim, nodeB);
    check("VB", vb, 5.0, 1e-6);

    /* Ток через R1 = 10/2000 = 5 мА. */
    check("ток R1", r1->current, 0.005, 1e-9);

    sim_destroy(sim);
}

/* ------------------------------------------------------------------ */
/* Тест схемы: два резистора параллельно                               */
/* ------------------------------------------------------------------ */

static void test_parallel(void)
{
    printf("Схема: два резистора параллельно (10В, 1к || 1к)\n");
    CircuitSim *sim = sim_create();

    /*
     * Источник 10В между узлом A (10,10) и землёй (10,30).
     * Два резистора параллельно между A и землёй.
     */
    sim_add_elm(sim, make_ground(10, 30));
    sim_add_elm(sim, make_vsource(10, 30, 10, 10, 10.0)); /* + на A(10,10) */
    sim_add_elm(sim, make_resistor(10, 10, 10, 30, 1000.0));
    sim_add_elm(sim, make_resistor(10, 10, 10, 30, 1000.0));

    analyze_circuit(sim);
    check_true("stamp_circuit успех", stamp_circuit(sim) == 0);
    check_true("run_circuit успех", run_circuit(sim) == 0);

    CircuitElm *r = sim->elms[2];
    /* Напряжение на резисторе = 10В, ток = 10/1000 = 10 мА. */
    check("ток через R", r->current, 0.010, 1e-9);

    sim_destroy(sim);
}

/* ------------------------------------------------------------------ */
/* Тесты фабрики и геометрии                                           */
/* ------------------------------------------------------------------ */

static void test_factory(void)
{
    printf("Фабрика: создание резистора через elm_create\n");

    CircuitElm *e = elm_create(ELM_RESISTOR, 16, 32, 48, 32);
    check_true("elm_create вернул элемент", e != NULL);
    if (!e)
        return;

    check_true("тип = ELM_RESISTOR", e->type == ELM_RESISTOR);
    check("сопротивление по умолчанию", e->params[0], 1000.0, 1e-9);

    /* Геометрия: setPoints вызван в конструкторе. */
    check_true("dn == 32", fabs(e->dn - 32.0) < 1e-9);
    check_true("point1 == (16,32)", e->point1.x == 16 && e->point1.y == 32);
    check_true("point2 == (48,32)", e->point2.x == 48 && e->point2.y == 32);
    check_true("bbox содержит (32,32)", elm_contains(e, 32, 32));
    check_true("bbox не содержит (32,100)", !elm_contains(e, 32, 100));

    /* Число выводов. */
    check_true("getPostCount == 2", e->getPostCount(e) == 2);
    Point p0 = elm_get_post(e, 0);
    Point p1 = elm_get_post(e, 1);
    check_true("post0 == (16,32)", p0.x == 16 && p0.y == 32);
    check_true("post1 == (48,32)", p1.x == 48 && p1.y == 32);

    elm_destroy(e);

    /* Неизвестный тип возвращает NULL. */
    check_true("elm_create(0) == NULL", elm_create(0, 0, 0, 0, 0) == NULL);
}

static void test_rotate_flip(void)
{
    printf("Геометрия: поворот и отражение\n");

    /* Горизонтальный элемент (16,16)-(48,16). */
    CircuitElm *e = elm_create(ELM_RESISTOR, 16, 16, 48, 16);

    /* Поворот на 90° по часовой стрелке вокруг первой точки:
     * (dx,dy)=(32,0) -> (0,32). */
    elm_rotate(e);
    check_true("после поворота x2==16", e->x2 == 16);
    check_true("после поворота y2==48", e->y2 == 48);

    /* Отражение меняет местами концы. */
    elm_flip(e);
    check_true("после отражения x==16,y==48", e->x == 16 && e->y == 48);
    check_true("после отражения x2==16,y2==16", e->x2 == 16 && e->y2 == 16);

    elm_destroy(e);
}

/* ------------------------------------------------------------------ */
/* Тесты компонентов палитры (через фабрику)                           */
/* ------------------------------------------------------------------ */

/* Провод объединяет два узла: схема с проводом должна считать так же,
 * как эквивалентная схема без него. */
static void test_wire_merges_nodes(void)
{
    printf("Схема: провод объединяет узлы\n");

    /* Источник 5В (по умолчанию) между землёй (10,30) и узлом (10,10).
     * R=1к от (30,10) к земле. Провод соединяет (10,10) и (30,10).
     * Ожидаем ток 5В/1к = 5 мА. */
    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(10, 30, 10, 30));
    CircuitElm *v = voltage_dc_create(10, 30, 10, 10); /* post1=(10,10) */
    sim_add_elm(sim, v);
    CircuitElm *w = wire_create(10, 10, 30, 10);
    sim_add_elm(sim, w);
    CircuitElm *r = elm_create(ELM_RESISTOR, 30, 10, 10, 30);
    sim_add_elm(sim, r);

    analyze_circuit(sim);
    check_true("stamp_circuit успех", stamp_circuit(sim) == 0);
    check_true("run_circuit успех", run_circuit(sim) == 0);

    /* Провод объединил (10,10) и (30,10): вывод провода 0 совпадает с
     * положительным выводом источника (post1), вывод 1 — с выводом R. */
    check_true("узел провода 0 == узел источника 1",
               w->nodes[0] == v->nodes[1]);
    check_true("узел провода 1 == узел резистора 0",
               w->nodes[1] == r->nodes[0]);
    check_true("провод не добавил отдельный узел", sim->nodeCount == 2);
    check("ток через R", r->current, 0.005, 1e-9);

    sim_destroy(sim);
}

/* Источник синуса: значение меняется во времени. */
static void test_sine_source(void)
{
    printf("Компонент: синусоидальный источник\n");

    CircuitSim *sim = sim_create();
    CircuitElm *v = elm_create(ELM_VOLTAGE_SINE, 10, 10, 10, 30);
    check_true("тип = ELM_VOLTAGE_SINE", v->type == ELM_VOLTAGE_SINE);
    check_true("getVoltageSourceCount == 1", v->getVoltageSourceCount(v) == 1);
    check_true("нелинейность = нет", v->nonLinear == NULL);

    elm_destroy(v);
    sim_destroy(sim);

    /* Реальная схема: синус 5В/40Гц + резистор 1к на землю.
     * В t=0 напряжение источника = 0, значит ток ~0. */
    CircuitSim *sim2 = sim_create();
    sim_add_elm(sim2, ground_create(10, 30, 10, 30));
    sim_add_elm(sim2, voltage_sine_create(10, 30, 10, 10)); /* + на (10,10) */
    CircuitElm *r = elm_create(ELM_RESISTOR, 10, 10, 10, 30);
    sim_add_elm(sim2, r);

    analyze_circuit(sim2);
    check_true("stamp_circuit успех", stamp_circuit(sim2) == 0);
    check_true("run_circuit успех", run_circuit(sim2) == 0);
    /* При t=0 синус равен 0 (фаза 0). */
    check("ток при t=0", r->current, 0.0, 1e-9);
    /* Узел 1 должен быть ~0В. */
    check("напряжение узла 1 при t=0", sim_node_voltage(sim2, 1), 0.0, 1e-9);

    sim_destroy(sim2);
}

/* Все компоненты палитры создаются фабрикой. */
static void test_palette_creation(void)
{
    printf("Фабрика: все компоненты этапа 3\n");
    int types[] = { ELM_RESISTOR, ELM_WIRE, ELM_GROUND,
                    ELM_VOLTAGE_DC, ELM_VOLTAGE_SINE,
                    ELM_CAPACITOR, ELM_INDUCTOR, ELM_SWITCH,
                    ELM_DIODE, ELM_TRANSISTOR };
    for (unsigned i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        CircuitElm *e = elm_create(types[i], 16, 16, 48, 16);
        char name[64];
        snprintf(name, sizeof(name), "создан тип %d", types[i]);
        check_true(name, e != NULL);
        elm_destroy(e);
    }
}

/* ------------------------------------------------------------------ */
/* Тесты этапа 4: реактивные и нелинейные компоненты                   */
/* ------------------------------------------------------------------ */

/* RC-разряд: конденсатор заряжен до 1 В, разряжается через резистор.
 * Через один шаг напряжение должно слегка упасть. */
static void test_rc_discharge(void)
{
    printf("Схема: RC-разряд\n");

    CircuitSim *sim = sim_create();
    sim->maxTimeStep = 1e-4;
    sim->timeStep = 1e-4;

    /* C между узлом A (10,10) и землёй (10,30), R параллельно. */
    sim_add_elm(sim, ground_create(10, 30, 10, 30));
    CircuitElm *c = capacitor_create(10, 10, 10, 30, 1e-5);
    c->params[1] = 1.0;            /* начальное напряжение 1 В */
    sim_add_elm(sim, c);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 10, 10, 10, 30)); /* 1к */

    analyze_circuit(sim);
    check_true("stamp_circuit успех", stamp_circuit(sim) == 0);

    /* Сбрасываем состояние конденсатора (начальное напряжение). */
    if (c->reset)
        c->reset(c);

    int rc = run_circuit(sim);
    check_true("run_circuit успех", rc == 0);

    /* Напряжение на конденсаторе должно упасть, но остаться > 0. */
    double v = c->volts[0] - c->volts[1];
    check_true("напряжение уменьшилось", v < 1.0 && v > 0.0);

    sim_destroy(sim);
}

/* Диод в прямом смещении: небольшой ток при прямом напряжении. */
static void test_diode_forward(void)
{
    printf("Схема: диод в прямом смещении\n");

    /* Источник 5В -> диод -> резистор 1к -> земля.
     * Ожидаем, что диод проводит: напряжение на нём ~0.6-0.8 В,
     * ток через резистор положителен. */
    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;

    sim_add_elm(sim, ground_create(40, 10, 40, 10));
    CircuitElm *v = voltage_dc_create(40, 10, 10, 10); /* + на (10,10) */
    v->params[2] = 5.0;   /* maxVoltage */
    sim_add_elm(sim, v);
    CircuitElm *d = diode_create(10, 10, 20, 10);
    sim_add_elm(sim, d);
    CircuitElm *r = elm_create(ELM_RESISTOR, 20, 10, 40, 10);
    sim_add_elm(sim, r);

    analyze_circuit(sim);
    check_true("stamp_circuit успех", stamp_circuit(sim) == 0);
    check_true("run_circuit успех", run_circuit(sim) == 0);
    check_true("схема нелинейная", sim->circuitNonLinear == 1);

    /* Диод в прямом смещении: ток положителен. */
    check_true("ток через диод > 0", d->current > 0.0);
    /* Напряжение на диоде в разумных пределах прямого падения. */
    double vd = d->volts[0] - d->volts[1];
    check_true("напряжение на диоде ~0.6-0.9В", vd > 0.5 && vd < 0.9);

    sim_destroy(sim);
}

/* Диод в обратном смещении: практически не проводит. */
static void test_diode_reverse(void)
{
    printf("Схема: диод в обратном смещении\n");

    /* Источник 5В -> диод (обратно) -> резистор -> земля.
     * Ток должен быть ничтожным. */
    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;

    sim_add_elm(sim, ground_create(40, 10, 40, 10));
    CircuitElm *v = voltage_dc_create(40, 10, 10, 10);
    v->params[2] = 5.0;
    sim_add_elm(sim, v);
    /* Диод развёрнут: анод к земле, катод к источнику. */
    CircuitElm *d = diode_create(20, 10, 10, 10);
    sim_add_elm(sim, d);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 20, 10, 40, 10));

    analyze_circuit(sim);
    stamp_circuit(sim);
    int rc = run_circuit(sim);
    check_true("run_circuit успех", rc == 0);

    check_true("обратный ток ничтожен", fabs(d->current) < 1e-6);

    sim_destroy(sim);
}

/* RL-цепь: катушка ограничивает нарастание тока. */
static void test_rl_step(void)
{
    printf("Схема: RL-нарастание тока\n");

    CircuitSim *sim = sim_create();
    sim->maxTimeStep = 1e-7;
    sim->timeStep = 1e-7;   /* << tau = L/R = 1e-6 */

    /* Источник 5В -> L -> R -> земля. */
    sim_add_elm(sim, ground_create(40, 10, 40, 10));
    CircuitElm *v = voltage_dc_create(40, 10, 10, 10);
    v->params[2] = 5.0;
    sim_add_elm(sim, v);
    CircuitElm *l = inductor_create(10, 10, 20, 10, 1e-3);
    sim_add_elm(sim, l);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 20, 10, 40, 10));

    analyze_circuit(sim);
    stamp_circuit(sim);

    /* Несколько шагов — ток должен нарастать. */
    double prev = 0;
    int growing = 1;
    for (int i = 0; i < 5; i++) {
        run_circuit(sim);
        if (l->current < prev - 1e-12)
            growing = 0;
        prev = l->current;
    }
    check_true("ток через катушку нарастает", growing && l->current > 0.0);

    sim_destroy(sim);
}

/* Переключатель: замкнут — проводит, разомкнут — нет. */
static void test_switch(void)
{
    printf("Компонент: выключатель\n");

    CircuitSim *sim = sim_create();
    CircuitElm *s = switch_create(10, 10, 30, 10, 0);
    check_true("замкнут по умолчанию", elm_switch_is_closed(s));
    elm_switch_toggle(s);
    check_true("после переключения разомкнут", !elm_switch_is_closed(s));

    /* Зона переключения: центр (у рычага) — внутри, точка у самого контакта
     * (вне полосы между lead1/lead2/ps) — снаружи. */
    check_true("зона: центр внутри", elm_switch_in_toggle_zone(s, 20, 10));
    check_true("зона: точка у вывода снаружи",
               !elm_switch_in_toggle_zone(s, 20, 40));

    sim_add_elm(sim, ground_create(40, 10, 40, 10));
    CircuitElm *v = voltage_dc_create(40, 10, 10, 10);
    v->params[2] = 5.0;
    sim_add_elm(sim, v);
    sim_add_elm(sim, s);
    CircuitElm *r = elm_create(ELM_RESISTOR, 30, 10, 40, 10);
    sim_add_elm(sim, r);

    analyze_circuit(sim);
    stamp_circuit(sim);
    run_circuit(sim);
    /* Разомкнут: ток через резистор практически 0. */
    check_true("разомкнут: ток ~0", fabs(r->current) < 1e-6);

    /* Замыкаем и пересобираем. */
    elm_switch_toggle(s);
    analyze_circuit(sim);
    stamp_circuit(sim);
    run_circuit(sim);
    check_true("замкнут: ток ~5мА", fabs(r->current - 0.005) < 1e-3);

    sim_destroy(sim);
}

/* Транзистор: NPN-транзистор в активном режиме даёт ток коллектора. */
static void test_transistor_npn(void)
{
    printf("Схема: NPN-транзистор\n");

    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;

    /* Транзистор: point1 — база, коллектор/эмиттер — из геометрии. */
    CircuitElm *t = transistor_create(10, 10, 30, 10, 0); /* NPN */
    Point base = elm_get_post(t, 0);
    Point coll = elm_get_post(t, 1);
    Point emit = elm_get_post(t, 2);
    printf("    база=(%d,%d) коллектор=(%d,%d) эмиттер=(%d,%d)\n",
           base.x, base.y, coll.x, coll.y, emit.x, emit.y);

    /* Эмиттер — на землю. */
    sim_add_elm(sim, ground_create(emit.x, emit.y, emit.x, emit.y));

    /* Vcc=5В: + на коллекторе, - на эмиттере (земле). */
    CircuitElm *vcc = voltage_dc_create(emit.x, emit.y, coll.x, coll.y);
    vcc->params[2] = 5.0;
    sim_add_elm(sim, vcc);

    /* Rc=1к от коллектора к эмиттеру. */
    CircuitElm *rc = elm_create(ELM_RESISTOR, coll.x, coll.y, emit.x, emit.y);
    rc->params[0] = 1000.0;
    sim_add_elm(sim, rc);

    /* Vb=5В: + на базе, - на эмиттере (земле). */
    CircuitElm *vb = voltage_dc_create(emit.x, emit.y, base.x, base.y);
    vb->params[2] = 5.0;
    sim_add_elm(sim, vb);

    sim_add_elm(sim, t);

    analyze_circuit(sim);
    check_true("stamp_circuit успех", stamp_circuit(sim) == 0);
    check_true("run_circuit успех", run_circuit(sim) == 0);
    check_true("схема нелинейная", sim->circuitNonLinear == 1);

    /* Ток коллектора должен быть существенно больше нуля. */
    check_true("ток коллектора > 0", t->current > 0.0);

    sim_destroy(sim);
}

/* ------------------------------------------------------------------ */
/* Крайние случаи                                                      */
/* ------------------------------------------------------------------ */

static void test_empty_circuit(void)
{
    printf("Крайний случай: пустая схема\n");
    CircuitSim *sim = sim_create();
    check_true("analyze пустой схемы", analyze_circuit(sim) == 0);
    check_true("stamp пустой схемы", stamp_circuit(sim) == 0);
    check_true("run пустой схемы", run_circuit(sim) == 0);
    sim_destroy(sim);
}

static void test_ground_only(void)
{
    printf("Крайний случай: только земля\n");
    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(10, 10, 10, 10));
    analyze_circuit(sim);
    check_true("stamp только земли", stamp_circuit(sim) == 0);
    check_true("run только земли", run_circuit(sim) == 0);
    check_true("один узел", sim->nodeCount == 1);
    sim_destroy(sim);
}

static void test_short_circuit(void)
{
    printf("Крайний случай: источник замкнут проводом\n");
    /* Источник 5В, оба вывода соединены проводом -> узел один,
     * напряжение не определено (вырожденная матрица). Не должно
     * приводить к падению/зависанию. */
    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;
    CircuitElm *v = voltage_dc_create(10, 10, 10, 30);
    v->params[2] = 5.0;
    sim_add_elm(sim, v);
    sim_add_elm(sim, wire_create(10, 10, 10, 30));
    analyze_circuit(sim);
    stamp_circuit(sim);
    int rc = run_circuit(sim);
    /* Либо ошибка (вырожденная матрица), либо корректный результат —
     * главное, что нет падения. */
    check_true("нет падения на замкнутом источнике", rc == 0 || rc == -1);
    sim_destroy(sim);
}

static void test_singular_matrix(void)
{
    printf("Крайний случай: вырожденная матрица (два источника параллельно)\n");
    /* Два идеальных источника напряжения на одних узлах — вырожденная
     * матрица; ядро должно сообщить об ошибке, а не упасть. */
    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(10, 30, 10, 30));
    CircuitElm *v1 = voltage_dc_create(10, 30, 10, 10);
    v1->params[2] = 5.0;
    sim_add_elm(sim, v1);
    CircuitElm *v2 = voltage_dc_create(10, 30, 10, 10);
    v2->params[2] = 3.0;
    sim_add_elm(sim, v2);
    analyze_circuit(sim);
    int rc = stamp_circuit(sim);
    check_true("вырожденность обнаружена или схема решена", rc == 0 || rc == -1);
    sim_destroy(sim);
}

int main(void)
{
    printf("=== Тесты численного ядра CircuitVisualizer ===\n\n");
    test_lu_2x2();
    test_lu_3x3();
    test_lu_singular();
    printf("\n");
    test_voltage_divider();
    printf("\n");
    test_parallel();
    printf("\n");
    test_factory();
    printf("\n");
    test_rotate_flip();
    printf("\n");
    test_wire_merges_nodes();
    printf("\n");
    test_sine_source();
    printf("\n");
    test_palette_creation();
    printf("\n");
    test_rc_discharge();
    printf("\n");
    test_rl_step();
    printf("\n");
    test_switch();
    printf("\n");
    test_diode_forward();
    printf("\n");
    test_diode_reverse();
    printf("\n");
    test_transistor_npn();
    printf("\n");
    test_empty_circuit();
    printf("\n");
    test_ground_only();
    printf("\n");
    test_short_circuit();
    printf("\n");
    test_singular_matrix();
    printf("\n");

    if (g_failures == 0) {
        printf("ВСЕ ТЕСТЫ ПРОЙДЕНЫ.\n");
        return 0;
    }
    printf("ПРОВАЛЕНО ТЕСТОВ: %d\n", g_failures);
    return 1;
}
