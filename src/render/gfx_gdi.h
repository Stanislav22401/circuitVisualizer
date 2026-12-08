/*
 * render/gfx_gdi.h — GDI-бэкенд абстракции Gfx.
 */
#ifndef CV_GFX_GDI_H
#define CV_GFX_GDI_H

#include <windows.h>
#include "core/gfx.h"

/* Создать Gfx поверх указанного HDC. */
Gfx *gfx_gdi_create(HDC hdc);

/* Уничтожить Gfx. */
void gfx_gdi_destroy(Gfx *g);

#endif /* CV_GFX_GDI_H */
