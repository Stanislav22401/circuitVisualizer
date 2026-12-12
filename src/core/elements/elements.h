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

/* Конденсатор ёмкостью c (Ф). */
CircuitElm *capacitor_create(int x, int y, int x2, int y2, double c);

/* Катушка индуктивности L (Гн). */
CircuitElm *inductor_create(int x, int y, int x2, int y2, double l);

/* Выключатель SPST; open != 0 — разомкнут. */
CircuitElm *switch_create(int x, int y, int x2, int y2, int open);

/* Переключить состояние выключателя. */
void elm_switch_toggle(CircuitElm *e);
int  elm_switch_is_closed(CircuitElm *e);

/* Попадает ли точка (px,py) в зону переключения выключателя. */
int  elm_switch_in_toggle_zone(CircuitElm *e, int px, int py);

/* Диод (нелинейный). */
CircuitElm *diode_create(int x, int y, int x2, int y2);

/* Биполярный транзистор; pnp != 0 — PNP, иначе NPN (нелинейный). */
CircuitElm *transistor_create(int x, int y, int x2, int y2, int pnp);

#endif /* CV_ELEMENTS_H */
