/*
 * app.h — общие типы, константы и прототипы CircuitVisualizer.
 *
 * Этот заголовок подключается всеми модулями приложения.
 * Здесь размещаются: версия, идентификаторы ресурсов, команды меню,
 * типы элементов и общие прототипы.
 */
#ifndef APP_H
#define APP_H

#define WIN32_LEAN_AND_MEAN

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>

#include "../res/resource.h"

/* ------------------------------------------------------------------ */
/* Информация о приложении                                             */
/* ------------------------------------------------------------------ */

#define APP_NAME        L"CircuitVisualizer"
#define APP_TITLE       L"CircuitVisualizer"
#define APP_VERSION     L"0.1.0"

/* ------------------------------------------------------------------ */
/* Классы окон                                                         */
/* ------------------------------------------------------------------ */

#define WNDCLASS_MAIN   L"CircuitVisualizerMainWnd"

/* ------------------------------------------------------------------ */
/* Типы элементов схемы (палитра MVP)                                  */
/* ------------------------------------------------------------------ */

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

/* ------------------------------------------------------------------ */
/* Общие константы                                                     */
/* ------------------------------------------------------------------ */

#define DEFAULT_WINDOW_W    1024
#define DEFAULT_WINDOW_H    768
#define GRID_STEP           16      /* шаг сетки в пикселях по умолчанию */
#define TIMER_SIMULATION    1       /* идентификатор таймера симуляции */

/* ------------------------------------------------------------------ */
/* UI: главное окно (ui/window.c)                                      */
/* ------------------------------------------------------------------ */

ATOM window_register_class(HINSTANCE hInstance, HICON hIcon, HICON hIconSm);
HWND window_create(HINSTANCE hInstance, int nCmdShow);

#endif /* APP_H */
