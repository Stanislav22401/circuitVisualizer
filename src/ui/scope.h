/*
 * ui/scope.h — окно осциллографа (Win32).
 */
#ifndef CV_UI_SCOPE_H
#define CV_UI_SCOPE_H

#include <windows.h>
#include "core/scope.h"

/* Зарегистрировать класс окна осциллографа. */
int  scope_window_register(HINSTANCE hInstance);

/* Создать окно осциллографа, привязанное к модели Scope. */
HWND scope_window_create(HINSTANCE hInstance, HWND hParent, Scope *scope);

/* Запросить перерисовку, если окно видимо. */
void scope_window_refresh(HWND hScope);

#endif /* CV_UI_SCOPE_H */
