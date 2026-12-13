/*
 * core/scope.h — модель осциллографа (независимо от UI).
 *
 * Как и в circuitjs1 (Scope.java / ScopePlot), точка пишется в буфер не
 * каждый шаг симуляции, а раз в интервал модельного времени
 * sampleDt = maxTimeStep * plotSpeed. Поэтому горизонтальная ось — это
 * время, а картинка не зависит от скорости расчёта (iterPerFrame) и от
 * адаптивного изменения шага.
 *
 * Для каждой точки хранятся min и max значения за интервал: быстрые
 * сигналы рисуются вертикальной полосой, а не зигзагом (антиалиасинг).
 *
 * Модуль не зависит от Win32 и тестируется автономно; UI (ui/scope.c)
 * только читает данные и рисует.
 */
#ifndef CV_SCOPE_H
#define CV_SCOPE_H

#include "sim.h"

#define SCOPE_MAX_CHANNELS 4
#define SCOPE_MIN_CAP      256    /* начальный размер буфера (степень двойки) */
#define SCOPE_MAX_CAP      16384  /* предельный размер буфера */

/* Тип сигнала канала. */
typedef enum ScopeSignal {
    SCOPE_VOLTAGE = 0,
    SCOPE_CURRENT = 1
} ScopeSignal;

/* Один канал. Кольцевые буферы min/max/времени на точку. */
typedef struct ScopeChannel {
    int          used;         /* канал активен */
    int          visible;      /* отображать сигнал (checkbox) */
    CircuitElm  *elm;          /* источник сигнала */
    int          signal;       /* SCOPE_VOLTAGE / SCOPE_CURRENT */
    double      *minVal;       /* min за интервал точки */
    double      *maxVal;       /* max за интервал точки */
    double      *tval;         /* модельное время точки, с */
    int          head;         /* индекс следующей записи */
    int          count;        /* сколько точек записано */
} ScopeChannel;

/* Осциллограф. */
typedef struct Scope {
    ScopeChannel ch[SCOPE_MAX_CHANNELS];
    int          channelCount;
    int          cap;          /* размер буферов (степень двойки) */
    double       timeRange;    /* длительность окна времени, с (задаёт пользователь) */
    int          viewPoints;   /* сколько точек по ширине графика (задаёт UI) */
    double       unitsPerDiv;  /* цена деления по вертикали (ручная) */
    double       lastSampleT;  /* время последней записанной точки */
    CircuitSim  *sim;          /* привязанный симулятор */
} Scope;

/* Жизненный цикл. */
Scope *scope_create(void);
void   scope_destroy(Scope *s);

/* Привязать осциллограф к симулятору: при удалении элемента каналы,
 * ссылающиеся на него, автоматически сбрасываются. */
void   scope_attach_sim(Scope *s, CircuitSim *sim);

/* Добавить канал (источник + тип сигнала). Возвращает индекс или -1. */
int    scope_add_channel(Scope *s, CircuitElm *elm, int signal);

/* Удалить канал по индексу. */
void   scope_remove_channel(Scope *s, int index);

/* Убрать каналы, ссылающиеся на удалённый элемент (или на все, если elm==NULL). */
void   scope_detach_elm(Scope *s, CircuitElm *elm);

/* Сделать выборку по всем каналам (вызывается на каждом шаге; запись в
 * буфер происходит раз в интервал времени sampleDt). */
void   scope_sample(Scope *s);

/* Установить длительность окна времени (диапазон захвата), в секундах.
 * 0 — не задано (используется значение по умолчанию). */
void   scope_set_time_range(Scope *s, double seconds);
double scope_time_range(const Scope *s);

/* Сообщить осциллографу, сколько точек укладывается по ширине графика
 * (влияет на шаг выборки и размер буфера). Вызывает UI. */
void   scope_set_view_points(Scope *s, int points);

/* Цена деления по вертикали (ручная). По умолчанию 5. */
void   scope_set_units_per_div(Scope *s, double upDiv);
double scope_units_per_div(const Scope *s);

/* Показать/скрыть сигнал канала (checkbox в окне осциллографа). */
void   scope_set_channel_visible(Scope *s, int idx, int visible);
int    scope_channel_visible(const Scope *s, int idx);

/* Текущее значение канала (свежая точка). */
double scope_channel_value(const ScopeChannel *ch);

/* Число точек канала, доступных для отображения. */
int    scope_point_count(const Scope *s, int idx);

/* Параметры точки back (0 — самая свежая): время и min/max значения. */
void   scope_point(const Scope *s, int idx, int back,
                   double *t, double *min, double *max);

/* Диапазон значений канала по последним n точкам. */
void   scope_range(const Scope *s, int idx, int n, double *min, double *max);

/* Очистить все данные. */
void   scope_clear(Scope *s);

#endif /* CV_SCOPE_H */
