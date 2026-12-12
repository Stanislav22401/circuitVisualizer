/*
 * core/editor.c — реализация состояния редактора схемы.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "editor.h"
#include "serialize.h"

/* Максимальный размер сериализованной схемы. */
#define SNAP_MAX (1024 * 256)

Editor *editor_create(CircuitSim *sim)
{
    Editor *ed = (Editor *)calloc(1, sizeof(Editor));
    ed->sim = sim;
    ed->scale = 1.0;
    ed->pendingType = 0;
    ed->dragPost = -1;
    ed->dragPostElm = -1;
    return ed;
}

void editor_destroy(Editor *ed)
{
    if (!ed)
        return;
    for (int i = 0; i < ed->undoTop; i++)
        free(ed->undo[i]);
    for (int i = 0; i < ed->redoTop; i++)
        free(ed->redo[i]);
    free(ed->selBase);
    free(ed->dragGroupElm);
    free(ed->dragGroupPost);
    free(ed->selection);
    free(ed);
}

/* ------------------------------------------------------------------ */
/* Выделение                                                           */
/* ------------------------------------------------------------------ */

void editor_clear_selection(Editor *ed)
{
    ed->selCount = 0;
}

int editor_is_selected(Editor *ed, int index)
{
    for (int i = 0; i < ed->selCount; i++)
        if (ed->selection[i] == index)
            return 1;
    return 0;
}

void editor_select(Editor *ed, int index, int add)
{
    if (!add)
        ed->selCount = 0;
    if (index < 0)
        return;
    if (editor_is_selected(ed, index))
        return;
    if (ed->selCount >= ed->selCap) {
        ed->selCap = ed->selCap ? ed->selCap * 2 : 8;
        ed->selection = (int *)realloc(ed->selection,
                                       (size_t)ed->selCap * sizeof(int));
    }
    ed->selection[ed->selCount++] = index;
}

void editor_select_all(Editor *ed)
{
    ed->selCount = 0;
    for (int i = 0; i < ed->sim->elmCount; i++)
        editor_select(ed, i, 1);
}

/* ------------------------------------------------------------------ */
/* История                                                             */
/* ------------------------------------------------------------------ */

static char *snapshot(CircuitSim *sim)
{
    char *buf = (char *)malloc(SNAP_MAX);
    if (!buf)
        return NULL;
    sim_serialize(sim, buf, SNAP_MAX);
    return buf;
}

void editor_push_undo(Editor *ed)
{
    char *snap = snapshot(ed->sim);
    if (!snap)
        return;

    /* Освобождаем самый старый снимок, если стек полон. */
    if (ed->undoTop == EDITOR_UNDO_DEPTH) {
        free(ed->undo[0]);
        for (int i = 0; i < EDITOR_UNDO_DEPTH - 1; i++)
            ed->undo[i] = ed->undo[i + 1];
        ed->undoTop--;
    }
    ed->undo[ed->undoTop++] = snap;

    /* Новое действие обнуляет стек повторов. */
    for (int i = 0; i < ed->redoTop; i++)
        free(ed->redo[i]);
    ed->redoTop = 0;
}

int editor_undo(Editor *ed)
{
    if (ed->undoTop == 0)
        return 0;

    /* Текущее состояние -> в стек повторов. */
    char *cur = snapshot(ed->sim);
    if (ed->redoTop < EDITOR_UNDO_DEPTH)
        ed->redo[ed->redoTop++] = cur;
    else
        free(cur);

    char *snap = ed->undo[--ed->undoTop];
    sim_deserialize(ed->sim, snap);
    free(snap);
    editor_clear_selection(ed);
    ed->dirty = 1;
    return 1;
}

int editor_redo(Editor *ed)
{
    if (ed->redoTop == 0)
        return 0;

    char *cur = snapshot(ed->sim);
    if (ed->undoTop < EDITOR_UNDO_DEPTH)
        ed->undo[ed->undoTop++] = cur;
    else
        free(cur);

    char *snap = ed->redo[--ed->redoTop];
    sim_deserialize(ed->sim, snap);
    free(snap);
    editor_clear_selection(ed);
    ed->dirty = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Операции редактирования                                             */
/* ------------------------------------------------------------------ */

void editor_begin_add(Editor *ed, int type)
{
    ed->pendingType = type;
    ed->adding = 0;
}

/* Один клик при добавлении. Возвращает 1, если элемент создан.
 *
 * Режим добавления «залипающий» (как в circuitjs1): после установки
 * элемента тип остаётся активным, чтобы ставить следующий такой же, не
 * выбирая его заново. Выход — editor_cancel_add (Esc) или выбор другого
 * элемента. */
int editor_add_click(Editor *ed, int x, int y)
{
    if (ed->pendingType == 0)
        return 0;

    /* Одновыводные элементы (земля) ставим сразу одним кликом. */
    if (ed->pendingType == ELM_GROUND) {
        editor_push_undo(ed);
        CircuitElm *g = elm_create(ed->pendingType, x, y, x, y);
        if (g) {
            sim_add_elm(ed->sim, g);
            editor_clear_selection(ed);
            editor_select(ed, ed->sim->elmCount - 1, 0);
            ed->dirty = 1;
        }
        ed->adding = 0;
        return 1;
    }

    if (!ed->adding) {
        /* Первый клик — закрепляем первую точку. */
        ed->adding = 1;
        ed->pendingX = x;
        ed->pendingY = y;
        ed->pendingEndX = x;
        ed->pendingEndY = y;
        return 0;
    }

    /* Второй клик — создаём элемент между точками. */
    editor_push_undo(ed);
    CircuitElm *e = elm_create(ed->pendingType,
                               ed->pendingX, ed->pendingY,
                               ed->pendingEndX, ed->pendingEndY);
    if (e) {
        sim_add_elm(ed->sim, e);
        editor_clear_selection(ed);
        editor_select(ed, ed->sim->elmCount - 1, 0);
        ed->dirty = 1;
    }
    ed->adding = 0;
    return 1;
}

void editor_add_move(Editor *ed, int x, int y)
{
    if (ed->adding) {
        ed->pendingEndX = x;
        ed->pendingEndY = y;
    }
}

void editor_cancel_add(Editor *ed)
{
    ed->adding = 0;
    ed->pendingType = 0;
}

CircuitElm *editor_make_ghost(Editor *ed)
{
    if (!ed->adding || ed->pendingType == 0)
        return NULL;
    return elm_create(ed->pendingType,
                      ed->pendingX, ed->pendingY,
                      ed->pendingEndX, ed->pendingEndY);
}

/* ------------------------------------------------------------------ */
/* Выделение рамкой (rubber-band)                                      */
/* ------------------------------------------------------------------ */

void editor_begin_select(Editor *ed, int x, int y, int add)
{
    ed->selecting = 1;
    ed->selRectX0 = ed->selRectX1 = x;
    ed->selRectY0 = ed->selRectY1 = y;

    /* Сохраняем прежнее выделение, если добавляем (Ctrl). */
    free(ed->selBase);
    ed->selBase = NULL;
    ed->selBaseCount = 0;
    if (add && ed->selCount > 0) {
        ed->selBase = (int *)malloc((size_t)ed->selCount * sizeof(int));
        if (ed->selBase) {
            memcpy(ed->selBase, ed->selection,
                   (size_t)ed->selCount * sizeof(int));
            ed->selBaseCount = ed->selCount;
        }
    }
}

void editor_select_move(Editor *ed, int x, int y)
{
    if (!ed->selecting)
        return;
    ed->selRectX1 = x;
    ed->selRectY1 = y;
}

void editor_end_select(Editor *ed)
{
    if (!ed->selecting)
        return;
    ed->selecting = 0;

    int x1 = ed->selRectX0 < ed->selRectX1 ? ed->selRectX0 : ed->selRectX1;
    int x2 = ed->selRectX0 > ed->selRectX1 ? ed->selRectX0 : ed->selRectX1;
    int y1 = ed->selRectY0 < ed->selRectY1 ? ed->selRectY0 : ed->selRectY1;
    int y2 = ed->selRectY0 > ed->selRectY1 ? ed->selRectY0 : ed->selRectY1;

    /* Начинаем с базового выделения (при Ctrl) или с пустого. */
    ed->selCount = 0;
    for (int i = 0; i < ed->selBaseCount; i++)
        editor_select(ed, ed->selBase[i], 1);

    /* Добавляем элементы, чей bbox пересекает рамку (как selectRect). */
    for (int i = 0; i < ed->sim->elmCount; i++) {
        CircuitElm *e = ed->sim->elms[i];
        if (e->bbox[0] <= x2 && e->bbox[2] >= x1 &&
            e->bbox[1] <= y2 && e->bbox[3] >= y1)
            editor_select(ed, i, 1);
    }

    free(ed->selBase);
    ed->selBase = NULL;
    ed->selBaseCount = 0;
}

void editor_cancel_select(Editor *ed)
{
    ed->selecting = 0;
    free(ed->selBase);
    ed->selBase = NULL;
    ed->selBaseCount = 0;
}

/* ------------------------------------------------------------------ */
/* Перетаскивание вывода-ручки                                         */
/* ------------------------------------------------------------------ */

void editor_begin_drag_post(Editor *ed, int elmIndex, int post,
                            int gx, int gy)
{
    ed->dragPostElm = elmIndex;
    ed->dragPost = post;

    /* Собираем все концы элементов, совпадающие с точкой захвата, чтобы
     * тянуть их вместе (как dragPost(..., all) в circuitjs1). */
    free(ed->dragGroupElm);
    free(ed->dragGroupPost);
    ed->dragGroupElm = NULL;
    ed->dragGroupPost = NULL;
    ed->dragGroupCount = 0;

    int cap = 0;
    for (int i = 0; i < ed->sim->elmCount; i++) {
        CircuitElm *e = ed->sim->elms[i];
        int nposts = e->getPostCount ? e->getPostCount(e) : 2;
        for (int p = 0; p < nposts && p < 2; p++) {
            /* Концы задаются точками (x,y)/(x2,y2) для p=0/1. */
            int px = (p == 0) ? e->x : e->x2;
            int py = (p == 0) ? e->y : e->y2;
            if (px != gx || py != gy)
                continue;
            if (ed->dragGroupCount >= cap) {
                cap = cap ? cap * 2 : 8;
                ed->dragGroupElm = (int *)realloc(ed->dragGroupElm,
                                                  (size_t)cap * sizeof(int));
                ed->dragGroupPost = (int *)realloc(ed->dragGroupPost,
                                                   (size_t)cap * sizeof(int));
            }
            ed->dragGroupElm[ed->dragGroupCount] = i;
            ed->dragGroupPost[ed->dragGroupCount] = p;
            ed->dragGroupCount++;
        }
    }
}

void editor_drag_post_to(Editor *ed, int x, int y)
{
    if (ed->dragPost < 0 || ed->dragPostElm < 0 ||
        ed->dragPostElm >= ed->sim->elmCount)
        return;
    int dx = x - ed->dragLastX;
    int dy = y - ed->dragLastY;
    if (dx == 0 && dy == 0)
        return;

    /* Двигаем все концы, собранные в группу (обычно это один конец, но
     * если в точке сошлись несколько выводов — все сразу). */
    if (ed->dragGroupCount == 0) {
        /* Точка захвата не совпала с концом (например, дробный пиксель) —
         * двигаем один захваченный вывод. */
        elm_move_point(ed->sim->elms[ed->dragPostElm], ed->dragPost, dx, dy);
    } else {
        for (int i = 0; i < ed->dragGroupCount; i++) {
            int ei = ed->dragGroupElm[i];
            if (ei >= 0 && ei < ed->sim->elmCount)
                elm_move_point(ed->sim->elms[ei], ed->dragGroupPost[i], dx, dy);
        }
    }

    ed->dragLastX = x;
    ed->dragLastY = y;
    ed->dirty = 1;
}

void editor_end_drag_post(Editor *ed)
{
    ed->dragPost = -1;
    ed->dragPostElm = -1;
    free(ed->dragGroupElm);
    free(ed->dragGroupPost);
    ed->dragGroupElm = NULL;
    ed->dragGroupPost = NULL;
    ed->dragGroupCount = 0;
}

void editor_delete_selection(Editor *ed)
{
    if (ed->selCount == 0)
        return;
    editor_push_undo(ed);

    /* Удаляем с конца, чтобы индексы не смещались. */
    for (int i = ed->selCount - 1; i >= 0; i--)
        sim_remove_elm(ed->sim, ed->selection[i]);
    editor_clear_selection(ed);
    ed->dirty = 1;
}

void editor_move_selection(Editor *ed, int dx, int dy)
{
    for (int i = 0; i < ed->selCount; i++) {
        CircuitElm *e = ed->sim->elms[ed->selection[i]];
        e->x += dx; e->y += dy;
        e->x2 += dx; e->y2 += dy;
        if (e->setPoints)
            e->setPoints(e);
    }
    if (ed->selCount)
        ed->dirty = 1;
}

void editor_rotate_selection(Editor *ed)
{
    for (int i = 0; i < ed->selCount; i++) {
        CircuitElm *e = ed->sim->elms[ed->selection[i]];
        elm_rotate(e);
    }
    if (ed->selCount)
        ed->dirty = 1;
}

void editor_flip_selection(Editor *ed)
{
    for (int i = 0; i < ed->selCount; i++) {
        CircuitElm *e = ed->sim->elms[ed->selection[i]];
        elm_flip(e);
    }
    if (ed->selCount)
        ed->dirty = 1;
}

void editor_copy(Editor *ed)
{
    ed->clipLen = 0;
    ed->clip[0] = '\0';
    char line[256];
    for (int i = 0; i < ed->selCount; i++) {
        CircuitElm *e = ed->sim->elms[ed->selection[i]];
        elm_dump(e, line, sizeof(line));
        int need = (int)strlen(line) + 1;
        if (ed->clipLen + need >= (int)sizeof(ed->clip))
            break;
        memcpy(ed->clip + ed->clipLen, line, (size_t)need);
        ed->clipLen += need - 1;
        ed->clip[ed->clipLen++] = '\n';
        ed->clip[ed->clipLen] = '\0';
    }
}

void editor_cut(Editor *ed)
{
    editor_copy(ed);
    editor_delete_selection(ed);
}

void editor_paste(Editor *ed, int atX, int atY)
{
    if (ed->clipLen == 0)
        return;

    editor_push_undo(ed);

    /* Определяем левый верхний угол вставки для смещения. */
    int minX = 1 << 30, minY = 1 << 30;
    char *p = ed->clip;
    /* Первый проход: найти минимальные координаты. */
    char work[EDITOR_CLIP_MAX * 64];
    memcpy(work, ed->clip, (size_t)ed->clipLen + 1);

    char *line = strtok(work, "\n");
    while (line) {
        CircuitElm *tmp = elm_from_dump(line);
        if (tmp) {
            if (tmp->x < minX) minX = tmp->x;
            if (tmp->y < minY) minY = tmp->y;
            elm_destroy(tmp);
        }
        line = strtok(NULL, "\n");
    }
    if (minX == (1 << 30)) { minX = 0; minY = 0; }

    int offX = atX - minX;
    int offY = atY - minY;

    /* Второй проход: создать и сместить. */
    memcpy(work, ed->clip, (size_t)ed->clipLen + 1);
    line = strtok(work, "\n");
    editor_clear_selection(ed);
    while (line) {
        CircuitElm *e = elm_from_dump(line);
        if (e) {
            e->x += offX; e->y += offY;
            e->x2 += offX; e->y2 += offY;
            if (e->setPoints)
                e->setPoints(e);
            sim_add_elm(ed->sim, e);
            editor_select(ed, ed->sim->elmCount - 1, 1);
        }
        line = strtok(NULL, "\n");
    }
    ed->dirty = 1;
    (void)p;
}

/* ------------------------------------------------------------------ */
/* Вид                                                                 */
/* ------------------------------------------------------------------ */

void editor_zoom(Editor *ed, double factor, int cx, int cy)
{
    double old = ed->scale;
    double ns = old * factor;
    if (ns < 0.25) ns = 0.25;
    if (ns > 4.0) ns = 4.0;
    if (ns == old)
        return;

    /* Сохраняем точку под курсором: мир = (экран - origin)/scale. */
    double wx = (cx - ed->originX) / old;
    double wy = (cy - ed->originY) / old;
    ed->scale = ns;
    ed->originX = (int)(cx - wx * ns);
    ed->originY = (int)(cy - wy * ns);
}

void editor_pan(Editor *ed, int dx, int dy)
{
    ed->originX += dx;
    ed->originY += dy;
}
