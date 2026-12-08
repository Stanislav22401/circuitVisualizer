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

#endif /* CV_ELEMENTS_H */
