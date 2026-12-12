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
#include "../res/icons.h"

/* ------------------------------------------------------------------ */
/* Информация о приложении                                             */
/* ------------------------------------------------------------------ */

#define APP_NAME        L"CircuitVisualizer"
#define APP_TITLE       L"CircuitVisualizer"
#define APP_VERSION     L"1.0.0"

/* ------------------------------------------------------------------ */
/* Классы окон                                                         */
/* ------------------------------------------------------------------ */

#define WNDCLASS_MAIN   L"CircuitVisualizerMainWnd"

/* ------------------------------------------------------------------ */
/* Общие константы                                                     */
/* ------------------------------------------------------------------ */

#define DEFAULT_WINDOW_W    1024
#define DEFAULT_WINDOW_H    768
#define GRID_STEP           16      /* шаг сетки в пикселях по умолчанию */
#define TIMER_SIMULATION    1       /* идентификатор таймера симуляции */
#define TIMER_SIM_MS        16      /* интервал таймера симуляции, мс (~60 FPS) */

/* ------------------------------------------------------------------ */
/* UI: главное окно (ui/window.c)                                      */
/* ------------------------------------------------------------------ */

ATOM window_register_class(HINSTANCE hInstance, HICON hIcon, HICON hIconSm);
HWND window_create(HINSTANCE hInstance, int nCmdShow);

/* ------------------------------------------------------------------ */
/* UI: диалоги (ui/dialog.c)                                           */
/* ------------------------------------------------------------------ */

struct CircuitElm;
int  dialog_edit_param(HWND hWnd, struct CircuitElm *elm, int paramIndex);
void dialog_about(HWND hWnd);
void dialog_shortcuts(HWND hWnd);

/* Диалог скорости: вернуть новое значение шагов на кадр или 0 при отмене.
 * frameDt — интервал кадров таймера (с), timeStep — шаг модельного времени. */
int  dialog_speed(HWND hWnd, int current, double frameDt, double timeStep);

#endif /* APP_H */
