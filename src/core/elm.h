/*
 * core/elm.h — интерфейс элемента схемы.
 *
 * В Java-оригинале CircuitElm — абстрактный класс с наследованием.
 * В C полиморфизм реализован через таблицу указателей на функции (vtable):
 * каждый конкретный компонент заполняет поля-указатели своими реализациями.
 *
 * Заголовок НЕ зависит от Win32 и может тестироваться автономно.
 */
#ifndef CV_ELM_H
#define CV_ELM_H

#include <stdio.h>

#include "gfx.h"

/* Максимальное число выводов у компонента (транзистор — 3, с запасом 4). */
#define ELM_MAX_POSTS 4

/* Типы элементов схемы (палитра MVP). */
typedef enum ElmType {
    ELM_RESISTOR = 1,
    ELM_WIRE,
    ELM_GROUND,
    ELM_VOLTAGE_DC,
    ELM_VOLTAGE_SINE,
    ELM_CAPACITOR,
    ELM_INDUCTOR,
    ELM_SWITCH,
    ELM_DIODE,
    ELM_TRANSISTOR
} ElmType;

/* Точка в целочисленных координатах схемы. */
typedef struct Point {
    int x, y;
} Point;

typedef struct CircuitElm CircuitElm;
typedef struct CircuitSim  CircuitSim;

/*
 * Базовый элемент схемы.
 *
 * Поля данных общие для всех компонентов; поведение задаётся таблицей
 * виртуальных функций в конце структуры.
 */
struct CircuitElm {
    int type;                       /* тип компонента (ElmType) */

    /* Геометрия: элемент задаётся двумя точками (x,y) и (x2,y2). */
    int x, y, x2, y2;
    int flags;                      /* поворот, отражение */
    int selected;                   /* выделен пользователем */
    int noDiagonal;                 /* только горизонталь/вертикаль */

    int dx, dy, dsign;              /* разности и знак */
    double dn;                      /* длина элемента */
    double dpx1, dpy1;              /* единичная нормаль */

    Point point1, point2;           /* концы элемента */
    Point lead1, lead2;             /* концы «усов» (для 2-выводных) */

    int nodes[ELM_MAX_POSTS];       /* индекс узла для каждого вывода; -1 — не назначен */
    int voltSource;                 /* индекс источника напряжения в MNA; -1 — нет */
    double volts[ELM_MAX_POSTS];    /* потенциалы выводов */
    double current;                 /* ток через элемент */
    double curcount;                /* накопленный ток (для анимации) */

    double *params;                 /* параметры компонента (номинал и т.п.) */
    int paramCount;
    void *state;                    /* состояние компонента (реактивные элементы) */

    /* Ограничивающий прямоугольник (заполняет setPoints). */
    int bbox[4];                    /* x1, y1, x2, y2 */

    /* ---- таблица виртуальных функций ---- */
    void (*setPoints)(CircuitElm *e);
    void (*draw)(CircuitElm *e, Gfx *g);
    void (*stamp)(CircuitElm *e, CircuitSim *sim);
    void (*doStep)(CircuitElm *e, CircuitSim *sim);
    void (*startIteration)(CircuitElm *e, CircuitSim *sim);
    void (*stepFinished)(CircuitElm *e, CircuitSim *sim);
    void (*calculateCurrent)(CircuitElm *e);
    void (*reset)(CircuitElm *e);
    int  (*getPostCount)(CircuitElm *e);
    Point (*getPost)(CircuitElm *e, int n);
    int  (*getInternalNodeCount)(CircuitElm *e);
    int  (*getVoltageSourceCount)(CircuitElm *e);
    int  (*nonLinear)(CircuitElm *e);
    void (*setVoltageSource)(CircuitElm *e, int n, int vs);
    void (*setNodeVoltage)(CircuitElm *e, int n, double v);
    void (*setCurrent)(CircuitElm *e, int vn, double c);
    /* Ток, втекающий в вывод n (аналог getCurrentIntoNode в circuitjs1).
     * Нужен для вычисления токов проводов, где ток нельзя получить из
     * разности потенциалов. */
    double (*getCurrentIntoNode)(CircuitElm *e, int n);
    /* Обновить фазу точек тока (по умолчанию — по e->current). Элементы с
     * несколькими независимыми ветвями (транзистор) переопределяют это. */
    void (*updateDotCount)(CircuitElm *e, int running);
    void (*dump)(CircuitElm *e, char *buf, size_t n);
    void (*destroy)(CircuitElm *e);
};

/* ------------------------------------------------------------------ */
/* Фабрика и жизненный цикл                                            */
/* ------------------------------------------------------------------ */

/* Создать элемент заданного типа между точками (x,y) и (x2,y2).
 * Для одноклементных (земля) достаточно первой точки.
 * Возвращает NULL для неизвестного типа. */
CircuitElm *elm_create(int type, int x, int y, int x2, int y2);

/* Уничтожить элемент (вызывает vtable->destroy, если задана). */
void elm_destroy(CircuitElm *e);

/* ------------------------------------------------------------------ */
/* Общие помощники (реализации по умолчанию)                           */
/* ------------------------------------------------------------------ */

/* Базовая геометрия: заполнить point1/point2, dn, dsign, bbox. */
void elm_base_set_points(CircuitElm *e);

/* Рассчитать «усы» для 2-выводного элемента длины len. */
void elm_calc_leads(CircuitElm *e, int len);

/* Линейная интерполяция точки между a и b (доля f). */
void elm_interp_point(Point a, Point b, Point *c, double f);

/* Линейная интерполяция с перпендикулярным смещением g. */
void elm_interp_point_g(Point a, Point b, Point *c, double f, double g);

/* Две точки: доля f вдоль (a,b) со смещениями +g и -g перпендикулярно. */
void elm_interp_point2(Point a, Point b, Point *c, Point *d, double f, double g);

/* Установить ограничивающий прямоугольник от point1/point2 с запасом hs. */
void elm_set_bbox(CircuitElm *e, int hs);

/* Позиция n-го вывода. По умолчанию: 0 -> point1, 1 -> point2. */
Point elm_get_post(CircuitElm *e, int n);

/* Число выводов по умолчанию (2). */
int elm_default_post_count(CircuitElm *e);

/* Реализация setNodeVoltage по умолчанию: сохранить и пересчитать ток. */
void elm_default_set_node_voltage(CircuitElm *e, int n, double v);

/* Попадает ли точка (px,py) в ограничивающий прямоугольник элемента. */
int elm_contains(CircuitElm *e, int px, int py);

/* Повернуть элемент на 90° вокруг первой точки (вращает вторую точку). */
void elm_rotate(CircuitElm *e);

/* Поменять местами выводы (отражение). */
void elm_flip(CircuitElm *e);

/* Переместить конец n (0 — point1, 1 — point2) на (dx,dy) и пересчитать
 * геометрию. Аналог movePoint в circuitjs1. У элементов с noDiagonal
 * движение ограничивается одной осью, а нулевой размер запрещён. */
void elm_move_point(CircuitElm *e, int n, int dx, int dy);

/* Вернуть номер конца (0/1), если точка (px,py) близко к нему (в пределах
 * deltaSq по квадрату расстояния), иначе -1. Аналог
 * getHandleGrabbedClose в circuitjs1: у элементов короче minSize выводы
 * не «хватаются». */
int elm_handle_grabbed(CircuitElm *e, int px, int py, int deltaSq, int minSize);

/* Сбросить напряжения и ток. */
void elm_reset(CircuitElm *e);

/* Строка с типом и координатами (для отладки/тестов). */
void elm_dump(CircuitElm *e, char *buf, size_t n);

/* ------------------------------------------------------------------ */
/* Общие помощники отрисовки (реализованы в elm.c)                     */
/* ------------------------------------------------------------------ */

/* Нарисовать «усы» двухвыводного элемента (lead1..point1, lead2..point2). */
void elm_draw_leads(CircuitElm *e, Gfx *g);

/* Нарисовать выводы (точки подключения). */
void elm_draw_posts(CircuitElm *e, Gfx *g);

/* Нарисовать узел (точка соединения) в координатах (x,y). */
void elm_draw_post(Gfx *g, int x, int y);

/* Ток, втекающий в вывод n (по умолчанию: для двухвыводных n==0 -> -current,
 * иначе current; как getCurrentIntoNode в circuitjs1). */
double elm_get_current_into_node(CircuitElm *e, int n);

/* Цвет по напряжению: градиент серый -> зелёный (положит.) / красный (отриц.). */
GfxColor elm_voltage_color(double v);

/* Цвет по току: градиент серый -> голубой (положит.) / фиолетовый (отриц.). */
GfxColor elm_current_color(double i);

/* Цвет элемента с учётом режима Gfx (по напряжению или по току).
 * v — напряжение, i — ток элемента. */
GfxColor elm_body_color(Gfx *g, double v, double i);

/* ------------------------------------------------------------------ */
/* Анимация тока                                                       */
/* ------------------------------------------------------------------ */

/* Обновить накопленную фазу точек (curcount) по току элемента.
 * running — идёт ли симуляция (иначе фаза не меняется). */
void elm_update_dot_count(CircuitElm *e, int running);

/* Обновить один счётчик точек по току cur (аналог updateDotCount). */
double elm_update_dot_count_1(double cur, double cc, int running);

/* Нарисовать движущиеся точки вдоль отрезка (a,b) с фазой pos. */
void elm_draw_dots(Gfx *g, Point a, Point b, double pos);

/* ------------------------------------------------------------------ */
/* Подписи значений                                                    */
/* ------------------------------------------------------------------ */

/* Записать текстовое значение элемента (номинал/напряжение) в buf. */
void elm_value_text(CircuitElm *e, char *buf, size_t n);

/* ------------------------------------------------------------------ */
/* Редактирование параметров                                           */
/* ------------------------------------------------------------------ */

/* Число редактируемых параметров элемента. */
int elm_param_count(CircuitElm *e);

/* Название параметра i (напр. "Сопротивление"). */
const char *elm_param_name(CircuitElm *e, int i);
/* Единица измерения параметра i (напр. "Ом"). */
const char *elm_param_unit(CircuitElm *e, int i);

/* Краткое название типа элемента (напр. "Резистор"). */
const char *elm_type_name(int type);

/* Текущее значение параметра i. */
double elm_param_get(CircuitElm *e, int i);

/* Установить значение параметра i (с проверкой диапазона). */
void elm_param_set(CircuitElm *e, int i, double value);

/* Утилиты. */
int  elm_sign(int x);
int  elm_distance(Point a, Point b);

/* Конечность числа (без предупреждений о float-конверсии). */
int  dbl_finite(double v);

#endif /* CV_ELM_H */
