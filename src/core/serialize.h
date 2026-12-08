/*
 * core/serialize.h — сохранение/загрузка схемы в текстовый формат.
 *
 * Формат — по строке на элемент, аналогично оригинальному .cir:
 *   <тип> <x> <y> <x2> <y2> <flags> [параметры...]
 * Строки, начинающиеся с '#', — комментарии.
 *
 * Модуль не зависит от Win32 и используется редактором (undo/redo),
 * а также сохранением/загрузкой файлов (этап 9).
 */
#ifndef CV_SERIALIZE_H
#define CV_SERIALIZE_H

#include <stddef.h>
#include "sim.h"

/* Создать элемент из одной строки dump-формата. NULL при ошибке. */
CircuitElm *elm_from_dump(const char *line);

/* Записать схему в буфер. Возвращает число записанных байт (без '\0'). */
int  sim_serialize(CircuitSim *sim, char *buf, size_t n);

/* Загрузить схему из текста (предварительно очищает sim).
 * Возвращает 0 при успехе. */
int  sim_deserialize(CircuitSim *sim, const char *text);

/* Скопировать схему в другую (через сериализацию). */
int  sim_clone(CircuitSim *src, CircuitSim *dst);

#endif /* CV_SERIALIZE_H */
