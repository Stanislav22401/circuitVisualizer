/*
 * core/scope.h — модель осциллографа (независимо от UI).
 *
 * Кольцевой буфер значений на канал. Каждый канал привязан к элементу
 * схемы и типу сигнала (напряжение или ток). Модуль не зависит от Win32
 * и может тестироваться автономно; UI (ui/scope.c) только рисует данные.
 */
#ifndef CV_SCOPE_H
#define CV_SCOPE_H

#include "sim.h"

#define SCOPE_MAX_CHANNELS 4
#define SCOPE_BUF_SIZE     1024   /* степень двойки — удобно для кольца */

/* Тип сигнала канала. */
typedef enum ScopeSignal {
    SCOPE_VOLTAGE = 0,
    SCOPE_CURRENT = 1
} ScopeSignal;

/* Один канал. */
typedef struct ScopeChannel {
    int          used;         /* канал активен */
    CircuitElm  *elm;          /* источник сигнала */
    int          signal;       /* SCOPE_VOLTAGE / SCOPE_CURRENT */
    double       buf[SCOPE_BUF_SIZE];  /* кольцевой буфер значений */
    int          head;         /* индекс следующей записи */
    int          count;        /* сколько записей сделано */
    double       min, max;     /* диапазон для автомасштаба */
} ScopeChannel;

/* Осциллограф. */
typedef struct Scope {
    ScopeChannel ch[SCOPE_MAX_CHANNELS];
    int          channelCount;
    int          sampleCount;  /* всего сделано выборок */
    CircuitSim  *sim;          /* привязанный симулятор (для уведомлений) */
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

/* Сделать одну выборку по всем каналам (вызывается на каждом шаге). */
void   scope_sample(Scope *s);

/* Текущее значение канала. */
double scope_channel_value(const ScopeChannel *ch);

/* Получить значение канала idx в точке (0 — самая свежая). */
double scope_get(const Scope *s, int idx, int back);

/* Диапазон значений канала по последним n выборкам. */
void   scope_range(const Scope *s, int idx, int n, double *min, double *max);

/* Очистить все данные. */
void   scope_clear(Scope *s);

#endif /* CV_SCOPE_H */
