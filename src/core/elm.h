/*
 * core/elm.h — интерфейс элемента схемы.
 *
 * В Java-оригинале CircuitElm — абстрактный класс с наследованием.
 * В C полиморфизм реализован через таблицу указателей на функции (vtable):
 * каждый конкретный компонент заполняет поля-указатели своими реализациями.
 *
 * Заголовок НЕ зависит от Win32 и может тестироваться автономно.
 *
 * Примечание: на этапе 1 здесь определён только интерфейс, необходимый
 * численному ядру. Фабрика, геометрия и общие помощники появятся на этапе 2.
 */
#ifndef CV_ELM_H
#define CV_ELM_H

#include <stdio.h>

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
    int x, y;                       /* позиция в единицах сетки */
    int flags;                      /* поворот, отражение, выделение */

    int nodes[ELM_MAX_POSTS];       /* индекс узла для каждого вывода; -1 — не назначен */
    int voltSource;                 /* индекс источника напряжения в MNA; -1 — нет */
    double volts[ELM_MAX_POSTS];    /* потенциалы выводов */
    double current;                 /* ток через элемент */

    double *params;                 /* параметры компонента (номинал и т.п.) */
    int paramCount;

    /* Координаты выводов (в единицах сетки). */
    int postX[ELM_MAX_POSTS];
    int postY[ELM_MAX_POSTS];
    int postCount;

    /* ---- таблица виртуальных функций ---- */
    void (*stamp)(CircuitElm *e, CircuitSim *sim);
    void (*doStep)(CircuitElm *e, CircuitSim *sim);
    void (*calculateCurrent)(CircuitElm *e);
    void (*setPoints)(CircuitElm *e);
    int  (*getVoltageSourceCount)(CircuitElm *e);
    int  (*nonLinear)(CircuitElm *e);
    void (*setVoltageSource)(CircuitElm *e, int n, int vs);
    void (*setNodeVoltage)(CircuitElm *e, int n, double v);
    void (*destroy)(CircuitElm *e);
};

#endif /* CV_ELM_H */
