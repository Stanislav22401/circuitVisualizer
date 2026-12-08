/*
 * core/factory.c — фабрика компонентов.
 *
 * Создаёт элемент нужного типа по числовому коду (ElmType).
 * Каждый компонент реализован в отдельном модуле core/elements/.
 */
#include "elm.h"
#include "elements/elements.h"

CircuitElm *elm_create(int type, int x, int y, int x2, int y2)
{
    switch (type) {
    case ELM_RESISTOR:
        return resistor_create(x, y, x2, y2, 1000.0);
    case ELM_WIRE:
        return wire_create(x, y, x2, y2);
    case ELM_GROUND:
        return ground_create(x, y, x2, y2);
    case ELM_VOLTAGE_DC:
        return voltage_dc_create(x, y, x2, y2);
    case ELM_VOLTAGE_SINE:
        return voltage_sine_create(x, y, x2, y2);
    case ELM_CAPACITOR:
        return capacitor_create(x, y, x2, y2, 1e-5);
    case ELM_INDUCTOR:
        return inductor_create(x, y, x2, y2, 1.0);
    case ELM_SWITCH:
        return switch_create(x, y, x2, y2, 0);
    case ELM_DIODE:
        return diode_create(x, y, x2, y2);
    case ELM_TRANSISTOR:
        return transistor_create(x, y, x2, y2, 0);
    default:
        return NULL;
    }
}
