/*
 * core/elements/elements.h — конструкторы конкретных компонентов.
 *
 * Каждый компонент реализован в отдельном .c-файле и предоставляет
 * функцию-конструктор, которую вызывает фабрика elm_create().
 */
#ifndef CV_ELEMENTS_H
#define CV_ELEMENTS_H

#include "../elm.h"

/* Резистор с сопротивлением r (Ом). */
CircuitElm *resistor_create(int x, int y, int x2, int y2, double r);

/* Провод (объединяет свои два узла в один). */
CircuitElm *wire_create(int x, int y, int x2, int y2);

/* Земля (базовый узел схемы). */
CircuitElm *ground_create(int x, int y, int x2, int y2);

/* Источник постоянного напряжения. */
CircuitElm *voltage_dc_create(int x, int y, int x2, int y2);

/* Источник синусоидального напряжения. */
CircuitElm *voltage_sine_create(int x, int y, int x2, int y2);

#endif /* CV_ELEMENTS_H */
