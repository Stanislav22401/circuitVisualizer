/*
 * core/editor.h — состояние редактора схемы (независимо от UI).
 *
 * Содержит: выделение, стек отмен/повторов, буфер копирования,
 * зум/панорамирование и операции редактирования (добавить, удалить,
 * переместить, повернуть, отразить). UI-слой (ui/) транслирует
 * события мыши/клавиатуры в вызовы этих функций.
 */
#ifndef CV_EDITOR_H
#define CV_EDITOR_H

#include "sim.h"

#define EDITOR_UNDO_DEPTH 50
#define EDITOR_CLIP_MAX   256

typedef struct Editor {
    CircuitSim *sim;

    /* Выделение: массив индексов элементов. */
    int *selection;
    int  selCount;
    int  selCap;

    /* Перетаскивание. */
    int  dragging;                 /* перетаскивание всего элемента */
    int  dragStartX, dragStartY;   /* точка захвата в мировых координатах */
    int  dragLastX, dragLastY;

    /* Перетаскивание вывода-ручки (изменение размера/ориентации). */
    int  dragPost;                 /* индекс перетаскиваемого вывода или -1 */
    int  dragPostElm;              /* индекс элемента или -1 */
    int *dragGroupElm;             /* элементы, чьи выводы в захваченной точке */
    int *dragGroupPost;            /* номер вывода каждого из них */
    int  dragGroupCount;           /* размер группы */

    /* Добавление нового элемента (призрак под курсором). */
    int  pendingType;              /* ElmType или 0 */
    int  adding;                   /* идёт протягивание (после первого клика) */
    int  pendingX, pendingY;       /* первая точка (закреплена) */
    int  pendingEndX, pendingEndY; /* текущая вторая точка (следует за курсором) */

    /* Выделение рамкой (rubber-band). */
    int  selecting;                /* идёт протягивание рамки */
    int  selRectX0, selRectY0;     /* первый угол рамки (мировые координаты) */
    int  selRectX1, selRectY1;     /* текущий угол рамки */
    int *selBase;                  /* выделение до начала рамки (для Ctrl) */
    int  selBaseCount;

    /* Буфер копирования (текст). */
    char clip[EDITOR_CLIP_MAX * 64];
    int  clipLen;

    /* Отмена/повтор: кольцевые буферы снимков. */
    char *undo[EDITOR_UNDO_DEPTH];
    int   undoTop;
    char *redo[EDITOR_UNDO_DEPTH];
    int   redoTop;

    /* Вид. */
    double scale;
    int    originX, originY;

    int    dirty;                  /* есть несохранённые изменения */
} Editor;

/* Жизненный цикл. */
Editor *editor_create(CircuitSim *sim);
void    editor_destroy(Editor *ed);

/* ------------------------------------------------------------------ */
/* Выделение                                                           */
/* ------------------------------------------------------------------ */

void editor_clear_selection(Editor *ed);
void editor_select(Editor *ed, int index, int add);
void editor_select_all(Editor *ed);
int  editor_is_selected(Editor *ed, int index);

/* ------------------------------------------------------------------ */
/* История (отмена/повтор)                                             */
/* ------------------------------------------------------------------ */

/* Сохранить текущее состояние в стек отмены. Вызывать перед изменением. */
void editor_push_undo(Editor *ed);
int  editor_undo(Editor *ed);
int  editor_redo(Editor *ed);

/* ------------------------------------------------------------------ */
/* Операции редактирования                                             */
/* ------------------------------------------------------------------ */

/* Начать добавление элемента заданного типа. */
void editor_begin_add(Editor *ed, int type);

/* Обработать клик при добавлении.
 * Первый клик задаёт первый вывод, второй — второй вывод и создаёт элемент.
 * Возвращает 1, если элемент создан; 0, если только начато протягивание. */
int  editor_add_click(Editor *ed, int x, int y);

/* Обновить вторую точку «призрака» при движении курсора. */
void editor_add_move(Editor *ed, int x, int y);

/* Отменить начатое добавление. */
void editor_cancel_add(Editor *ed);

/* Построить временный элемент-«призрак» для отрисовки (или NULL). */
CircuitElm *editor_make_ghost(Editor *ed);

/* Начать выделение рамкой от точки (x,y) (мировые координаты).
 * add — добавить к текущему выделению (Ctrl), иначе заменить. */
void editor_begin_select(Editor *ed, int x, int y, int add);

/* Обновить второй угол рамки. */
void editor_select_move(Editor *ed, int x, int y);

/* Завершить выделение рамкой: выделить все элементы, чей bbox пересекает
 * рамку. */
void editor_end_select(Editor *ed);

/* Отменить выделение рамкой (без изменения выделения). */
void editor_cancel_select(Editor *ed);

/* Начать перетаскивание вывода elmIndex (post — 0/1) элемента.
 * Точка захвата (gx,gy) — мировые координаты вывода: все концы,
 * совпадающие с ней, будут двигаться вместе. */
void editor_begin_drag_post(Editor *ed, int elmIndex, int post,
                            int gx, int gy);

/* Перетащить вывод в мировую точку (x,y). */
void editor_drag_post_to(Editor *ed, int x, int y);

/* Завершить перетаскивание вывода. */
void editor_end_drag_post(Editor *ed);

/* Удалить выделенные. */
void editor_delete_selection(Editor *ed);

/* Переместить выделенные на (dx,dy) в мировых координатах. */
void editor_move_selection(Editor *ed, int dx, int dy);

/* Повернуть выделенные на 90° вокруг их опорной точки. */
void editor_rotate_selection(Editor *ed);

/* Отразить выделенные. */
void editor_flip_selection(Editor *ed);

/* Копировать/вырезать/вставить. */
void editor_copy(Editor *ed);
void editor_cut(Editor *ed);
void editor_paste(Editor *ed, int atX, int atY);

/* ------------------------------------------------------------------ */
/* Вид                                                                 */
/* ------------------------------------------------------------------ */

void editor_zoom(Editor *ed, double factor, int cx, int cy);
void editor_pan(Editor *ed, int dx, int dy);

#endif /* CV_EDITOR_H */
