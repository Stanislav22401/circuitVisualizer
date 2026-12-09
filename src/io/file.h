/*
 * io/file.h — сохранение/загрузка схем в файл и работа с буфером обмена.
 *
 * Модуль зависит от Win32 (диалоги comdlg32, буфер обмена), но не знает
 * о конкретном окне приложения: получает HWND для диалогов.
 */
#ifndef CV_IO_FILE_H
#define CV_IO_FILE_H

#include <windows.h>
#include "core/sim.h"

/* Расширение файлов схем. */
#define CIRCUIT_EXT      L"cvz"
#define CIRCUIT_FILTER   L"Схемы CircuitVisualizer (*.cvz)\0*.cvz\0" \
                         L"Текстовые файлы (*.txt)\0*.txt\0" \
                         L"Все файлы (*.*)\0*.*\0"

/* Состояние документа (текущий путь и флаг изменений). */
typedef struct Document {
    wchar_t path[MAX_PATH];   /* полный путь к файлу; пусто — новый */
    int     modified;         /* есть несохранённые изменения */
} Document;

/* Показать диалог открытия; при успехе вернуть путь в doc->path.
 * Возвращает 1, если пользователь выбрал файл. */
int file_open_dialog(HWND hWnd, Document *doc);

/* Показать диалог сохранения; при успехе вернуть путь в doc->path. */
int file_save_dialog(HWND hWnd, Document *doc);

/* Загрузить схему из файла doc->path. Возвращает 0 при успехе. */
int file_load(CircuitSim *sim, const Document *doc);

/* Сохранить схему в файл doc->path. Возвращает 0 при успехе. */
int file_save(CircuitSim *sim, Document *doc);

/* Обновить заголовок окна: имя файла + звёздочка изменений. */
void file_update_title(HWND hWnd, const Document *doc);

/* ------------------------------------------------------------------ */
/* Буфер обмена                                                       */
/* ------------------------------------------------------------------ */

/* Скопировать текст (UTF-8) в системный буфер обмена. */
int  clipboard_set_text(HWND hWnd, const char *utf8);

/* Прочитать текст (UTF-8) из буфера обмена в buf. Возвращает длину
 * или -1 при ошибке/пустом буфере. */
int  clipboard_get_text(HWND hWnd, char *buf, int maxLen);

#endif /* CV_IO_FILE_H */
