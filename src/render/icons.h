/*
 * render/icons.h — загрузка PNG-иконок из ресурсов в GDI+ и HBITMAP.
 *
 * Иконки встроены в exe как RCDATA-ресурсы (res/icons.rc) и декодируются
 * через GDI+ (PNG). Модуль изолирует GDI+ от остального кода.
 */
#ifndef CV_RENDER_ICONS_H
#define CV_RENDER_ICONS_H

#include <windows.h>
#include <commctrl.h>

/* Инициализировать/завершить GDI+ (вызывать по одному разу). */
void icons_init(void);
void icons_shutdown(void);

/* Загрузить PNG-иконку из ресурса с заданным ID в HBITMAP (32bpp, alpha).
 * size — желаемый размер стороны (иконка масштабируется). NULL при ошибке. */
HBITMAP icons_load_bitmap(HINSTANCE hInst, int resId, int size);

/* Создать ImageList с иконками из массива ID ресурсов.
 * size — размер иконок; возвращает HIMAGELIST или NULL. */
HIMAGELIST icons_create_imagelist(HINSTANCE hInst, const int *ids,
                                  int count, int size);

#endif /* CV_RENDER_ICONS_H */
