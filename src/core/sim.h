/*
 * core/sim.h — численное ядро симулятора (метод узловых потенциалов + LU).
 *
 * Модуль НЕ зависит от Win32 и может собираться/тестироваться отдельно.
 * Ядро решает систему линейных уравнений MNA; нелинейные элементы
 * (диод, транзистор) добавляются на этапе 4 и используют итерации Ньютона.
 *
 * Отличия от Java-оригинала (сознательные упрощения MVP):
 *   - Матрица не упрощается (simplifyMatrix опущен) — решается целиком.
 *     Это медленнее, но заметно проще и не влияет на результаты расчёта.
 *   - Провод моделируется резистором с малым сопротивлением, поэтому
 *     отдельный механизм wireInfoList не требуется.
 */
#ifndef CV_SIM_H
#define CV_SIM_H

#include "elm.h"

/* Узел схемы. */
typedef struct CircuitNode {
    int  internal;      /* внутренний узел компонента (напр. у транзистора) */
    int  linksCount;    /* число подключённых выводов */
    int  linksCap;
    struct CircuitNodeLink *links;
} CircuitNode;

/* Связь узла с выводом конкретного элемента. */
typedef struct CircuitNodeLink {
    CircuitElm *elm;
    int         num;    /* номер вывода элемента */
} CircuitNodeLink;

/* Симулятор схемы. */
typedef struct CircuitSim {
    CircuitElm **elms;          /* массив элементов */
    int         elmCount;
    int         elmCap;

    CircuitNode *nodes;         /* массив узлов */
    int         nodeCount;      /* число узлов, включая землю (индекс 0) */
    int         nodeCap;

    CircuitElm **voltageSources;/* элементы-источники напряжения */
    int         voltageSourceCount;

    double    **matrix;         /* MNA-матрица [matrixSize][matrixSize] */
    double     *rightSide;      /* правая часть */
    double    **origMatrix;     /* линейная часть матрицы (для Ньютона) */
    double     *origRightSide;
    int        *permute;        /* перестановки строк для LU */
    int         matrixSize;     /* текущий размер матрицы */

    double     *nodeVoltages;   /* решённые потенциалы узлов (без земли) */
    double     *lastNodeVoltages;
    int         circuitNonLinear;

    double      t;              /* текущее время симуляции */
    double      timeStep;
    double      maxTimeStep;
    double      minTimeStep;
    int         converged;
    int         subIterations;  /* номер итерации Ньютона на текущем шаге */
    int         adjustTimeStep; /* адаптивный шаг (этап 4) */
    int         dcAnalysisFlag; /* расчёт рабочей точки по постоянному току */

    int         nodeMapCount;   /* заполняется analyze_circuit */

    /* Слушатели удаления элементов (например, осциллограф). */
    struct ElmListener {
        void (*cb)(void *user, CircuitElm *e);
        void  *user;
    } listeners[4];
    int listenerCount;

    /* Диагностика. */
    int         stopFlag;
    const char *stopMessage;
} CircuitSim;

/* ------------------------------------------------------------------ */
/* Жизненный цикл                                                      */
/* ------------------------------------------------------------------ */

CircuitSim *sim_create(void);
void        sim_destroy(CircuitSim *sim);

/* Добавить элемент в схему (владение переходит симулятору). */
void        sim_add_elm(CircuitSim *sim, CircuitElm *e);
void        sim_clear(CircuitSim *sim);

/* Удалить элемент по индексу (освобождает память). */
void        sim_remove_elm(CircuitSim *sim, int index);

/* Удалить элемент по указателю. */
void        sim_remove_elm_ptr(CircuitSim *sim, CircuitElm *e);

/* Найти элемент, чей ограничивающий прямоугольник содержит точку
 * (x,y) в мировых координатах. Возвращает индекс или -1. */
int         sim_find_elm_at(CircuitSim *sim, int x, int y);

/* Подписаться на удаление элементов. Callback вызывается перед
 * освобождением памяти элемента, чтобы слушатели могли сбросить
 * ссылки (например, осциллограф). */
void        sim_add_elm_listener(CircuitSim *sim,
                                 void (*cb)(void *user, CircuitElm *e),
                                 void *user);

/* Отписаться от уведомлений об удалении элементов. */
void        sim_remove_elm_listener(CircuitSim *sim,
                                    void (*cb)(void *user, CircuitElm *e),
                                    void *user);

/* ------------------------------------------------------------------ */
/* Анализ и сборка матрицы                                             */
/* ------------------------------------------------------------------ */

/* Пронумеровать узлы, выделить землю, определить размер матрицы.
 * Возвращает 0 при успехе, -1 при ошибке. */
int  analyze_circuit(CircuitSim *sim);

/* Собрать матрицу (вызвать stamp() у всех элементов).
 * Возвращает 0 при успехе, -1 при ошибке. */
int  stamp_circuit(CircuitSim *sim);

/* Выполнить один шаг симуляции (итерации Ньютона + решение).
 * Возвращает 0 при успехе, -1 при ошибке. */
int  run_circuit(CircuitSim *sim);

/* ------------------------------------------------------------------ */
/* Штампы (заполнение матрицы). Перенесены из CirSim.java 1:1.         */
/* ------------------------------------------------------------------ */

void stamp_matrix(CircuitSim *sim, int i, int j, double x);
void stamp_right_side(CircuitSim *sim, int i, double x);
void stamp_non_linear(CircuitSim *sim, int i);
void stamp_resistor(CircuitSim *sim, int n1, int n2, double r);
void stamp_conductance(CircuitSim *sim, int n1, int n2, double r0);
void stamp_voltage_source(CircuitSim *sim, int n1, int n2, int vs, double v);
void stamp_voltage_source_noval(CircuitSim *sim, int n1, int n2, int vs);
void update_voltage_source(CircuitSim *sim, int vs, double v);
void stamp_current_source(CircuitSim *sim, int n1, int n2, double i);
void stamp_vcvs(CircuitSim *sim, int n1, int n2, double coef, int vs);
void stamp_vccs(CircuitSim *sim, int cn1, int cn2, int vn1, int vn2, double g);
void stamp_cccs(CircuitSim *sim, int n1, int n2, int vs, double gain);

/* ------------------------------------------------------------------ */
/* LU-разложение (порт 1:1 из CirSim.java)                             */
/* ------------------------------------------------------------------ */

int  lu_factor(double **a, int n, int *ipvt);
void lu_solve(double **a, int n, int *ipvt, double *b);

/* ------------------------------------------------------------------ */
/* Доступ к результатам                                                */
/* ------------------------------------------------------------------ */

/* Потенциал узла (0 — земля). */
double sim_node_voltage(CircuitSim *sim, int node);

#endif /* CV_SIM_H */
