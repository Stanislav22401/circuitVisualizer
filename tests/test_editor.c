/*
 * tests/test_editor.c — тесты редактора схемы и сериализации.
 *
 * Не требует Win32: проверяет выделение, добавление/удаление,
 * перемещение, поворот, отмену/повтор, копирование/вставку и
 * сохранение/загрузку через текстовый формат.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/sim.h"
#include "core/editor.h"
#include "core/serialize.h"
#include "core/elements/elements.h"

static int g_failures = 0;

static void check_true(const char *name, int cond)
{
    if (cond) {
        printf("  [ OK ] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        g_failures++;
    }
}

static Editor *make_editor(CircuitSim **simOut)
{
    CircuitSim *sim = sim_create();
    Editor *ed = editor_create(sim);
    *simOut = sim;
    return ed;
}

/* Сериализация: схема сохраняется и загружается без потерь. */
static void test_serialize_roundtrip(void)
{
    printf("Сериализация: сохранение/загрузка\n");

    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(100, 200, 100, 200));
    CircuitElm *r = elm_create(ELM_RESISTOR, 100, 100, 100, 200);
    r->params[0] = 4700.0;
    sim_add_elm(sim, r);
    CircuitElm *v = voltage_dc_create(200, 200, 200, 100);
    v->params[2] = 12.0;
    sim_add_elm(sim, v);

    char buf[4096];
    sim_serialize(sim, buf, sizeof(buf));
    check_true("сериализация не пуста", strlen(buf) > 0);

    CircuitSim *sim2 = sim_create();
    sim_deserialize(sim2, buf);
    check_true("число элементов совпадает", sim2->elmCount == sim->elmCount);

    /* Проверяем параметры резистора после загрузки. */
    int found = 0;
    for (int i = 0; i < sim2->elmCount; i++) {
        if (sim2->elms[i]->type == ELM_RESISTOR) {
            if (sim2->elms[i]->params[0] == 4700.0)
                found = 1;
        }
    }
    check_true("номинал резистора сохранён", found);

    sim_destroy(sim);
    sim_destroy(sim2);
}

/* Добавление элемента (протягивание: два клика). */
static void test_add(void)
{
    printf("Редактор: добавление элемента\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    /* Земля ставится одним кликом. */
    editor_begin_add(ed, ELM_GROUND);
    int created = editor_add_click(ed, 160, 160);
    check_true("земля создана одним кликом", created == 1);
    check_true("элемент добавлен", sim->elmCount == 1);
    check_true("элемент выделен", ed->selCount == 1);
    check_true("режим добавления сохраняется (залипающий)",
               ed->pendingType == ELM_GROUND);
    /* Выход из режима — Esc. */
    editor_cancel_add(ed);
    check_true("режим сброшен после отмены", ed->pendingType == 0);

    /* Двухвыводный элемент: два клика. */
    editor_begin_add(ed, ELM_RESISTOR);
    created = editor_add_click(ed, 100, 100);
    check_true("первый клик не создаёт элемент", created == 0);
    check_true("идёт протягивание", ed->adding == 1);
    editor_add_move(ed, 132, 100);
    created = editor_add_click(ed, 132, 100);
    check_true("второй клик создаёт элемент", created == 1);
    check_true("всего 2 элемента", sim->elmCount == 2);
    check_true("концы заданы протягиванием",
               sim->elms[1]->x == 100 && sim->elms[1]->x2 == 132);

    /* Призрак строится во время протягивания. */
    editor_begin_add(ed, ELM_RESISTOR);
    editor_add_click(ed, 200, 200);
    CircuitElm *ghost = editor_make_ghost(ed);
    check_true("призрак создан", ghost != NULL);
    if (ghost) {
        check_true("призрак в начальной точке", ghost->x == 200 && ghost->y == 200);
        elm_destroy(ghost);
    }
    editor_cancel_add(ed);
    check_true("призрак отменён", editor_make_ghost(ed) == NULL);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Удаление выделенного. */
static void test_delete(void)
{
    printf("Редактор: удаление\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    for (int i = 0; i < 3; i++)
        sim_add_elm(sim, elm_create(ELM_RESISTOR, i * 50, 0, i * 50, 50));
    editor_select(ed, 1, 0);
    editor_delete_selection(ed);
    check_true("осталось 2 элемента", sim->elmCount == 2);
    check_true("выделение очищено", ed->selCount == 0);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Перемещение. */
static void test_move(void)
{
    printf("Редактор: перемещение\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    CircuitElm *e = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    sim_add_elm(sim, e);
    editor_select(ed, 0, 0);
    editor_move_selection(ed, 16, 32);
    check_true("x сдвинут", e->x == 116 && e->x2 == 148);
    check_true("y сдвинут", e->y == 132 && e->y2 == 132);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Изменение размера перетаскиванием вывода-ручки. */
static void test_drag_post(void)
{
    printf("Редактор: перетаскивание вывода (размер)\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    CircuitElm *e = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    sim_add_elm(sim, e);

    /* Ручка второго вывода «хватается» рядом с (132,100). */
    check_true("ручка у конца 1 найдена",
               elm_handle_grabbed(e, 130, 100, 64, 256) == 1);
    check_true("ручка у конца 0 найдена",
               elm_handle_grabbed(e, 101, 100, 64, 256) == 0);
    check_true("вдали от выводов ручки нет",
               elm_handle_grabbed(e, 116, 100, 64, 256) == -1);

    /* Тянем второй вывод на +32 по X — элемент растягивается. */
    editor_begin_drag_post(ed, 0, 1, 132, 100);
    ed->dragLastX = 132; ed->dragLastY = 100;
    editor_drag_post_to(ed, 164, 100);
    check_true("конец растянут до 164", e->x2 == 164 && e->x == 100);
    editor_end_drag_post(ed);
    check_true("перетаскивание завершено", ed->dragPost == -1);

    /* Нулевой размер запрещён. */
    editor_begin_drag_post(ed, 0, 1, 164, 100);
    ed->dragLastX = 164; ed->dragLastY = 100;
    editor_drag_post_to(ed, 100, 100);
    check_true("нулевой размер не допущен", e->x2 != e->x);
    editor_end_drag_post(ed);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Совпавшие выводы нескольких элементов тянутся вместе. */
static void test_drag_shared_post(void)
{
    printf("Редактор: общий вывод (несколько элементов)\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    /* Два резистора с общим концом в точке (132,100). */
    CircuitElm *a = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    CircuitElm *b = elm_create(ELM_RESISTOR, 132, 100, 132, 132);
    sim_add_elm(sim, a);
    sim_add_elm(sim, b);

    /* Тянем общий конец на +16 по X: двигаются оба. */
    editor_begin_drag_post(ed, 0, 1, 132, 100);
    check_true("в группе 2 конца", ed->dragGroupCount == 2);
    ed->dragLastX = 132; ed->dragLastY = 100;
    editor_drag_post_to(ed, 148, 100);
    check_true("первый растянут", a->x2 == 148);
    check_true("второй сдвинут за общий конец", b->x == 148);
    editor_end_drag_post(ed);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Выделение рамкой. */
static void test_select_rect(void)
{
    printf("Редактор: выделение рамкой\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    /* Три резистора: два рядом, один в стороне. */
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 0, 0, 32, 0));
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 0, 50, 32, 50));
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 200, 200, 232, 200));

    /* Рамка накрывает первые два. */
    editor_begin_select(ed, -10, -10, 0);
    editor_select_move(ed, 50, 70);
    editor_end_select(ed);
    check_true("рамкой выделены 2 элемента", ed->selCount == 2);
    check_true("элемент 0 выделен", editor_is_selected(ed, 0));
    check_true("элемент 1 выделен", editor_is_selected(ed, 1));
    check_true("элемент 2 не выделен", !editor_is_selected(ed, 2));

    /* Ctrl+рамка добавляет к текущему выделению. */
    editor_begin_select(ed, 190, 190, 1);
    editor_select_move(ed, 250, 250);
    editor_end_select(ed);
    check_true("Ctrl+рамка добавила третий", ed->selCount == 3);

    /* Рамка без Ctrl заменяет выделение. */
    editor_begin_select(ed, 190, 190, 0);
    editor_select_move(ed, 250, 250);
    editor_end_select(ed);
    check_true("рамка заменила выделение", ed->selCount == 1);
    check_true("остался только элемент 2", editor_is_selected(ed, 2));

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Поворот. */
static void test_rotate(void)
{
    printf("Редактор: поворот\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    CircuitElm *e = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    sim_add_elm(sim, e);
    editor_select(ed, 0, 0);
    editor_rotate_selection(ed);
    /* (dx,dy)=(32,0) -> (0,32): x2=100, y2=132. */
    check_true("повёрнут на 90° по часовой", e->x2 == 100 && e->y2 == 132);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Отмена и повтор. */
static void test_undo_redo(void)
{
    printf("Редактор: отмена/повтор\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    /* Добавляем элемент вручную с push_undo. */
    editor_push_undo(ed);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 100, 100, 132, 100));
    check_true("после добавления 1 элемент", sim->elmCount == 1);

    editor_push_undo(ed);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 200, 100, 232, 100));
    check_true("после добавления 2 элемента", sim->elmCount == 2);

    editor_undo(ed);
    check_true("отмена вернула 1 элемент", sim->elmCount == 1);

    editor_redo(ed);
    check_true("повтор вернул 2 элемента", sim->elmCount == 2);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Копирование и вставка. */
static void test_copy_paste(void)
{
    printf("Редактор: копирование/вставка\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    CircuitElm *e = elm_create(ELM_RESISTOR, 100, 100, 132, 100);
    e->params[0] = 2200.0;
    sim_add_elm(sim, e);
    editor_select(ed, 0, 0);
    editor_copy(ed);
    check_true("буфер заполнен", ed->clipLen > 0);

    editor_paste(ed, 300, 300);
    check_true("элемент вставлен", sim->elmCount == 2);
    check_true("вставленный выделен", ed->selCount == 1);

    /* Вставленный элемент смещён к точке вставки. */
    CircuitElm *pasted = sim->elms[1];
    check_true("номинал сохранён", pasted->params[0] == 2200.0);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Зум и панорамирование. */
static void test_zoom_pan(void)
{
    printf("Редактор: зум/панорамирование\n");
    CircuitSim *sim;
    Editor *ed = make_editor(&sim);

    double s0 = ed->scale;
    editor_zoom(ed, 1.1, 0, 0);
    check_true("масштаб увеличился", ed->scale > s0);

    editor_zoom(ed, 100.0, 0, 0);
    check_true("масштаб ограничен сверху", ed->scale <= 4.0);
    editor_zoom(ed, 0.001, 0, 0);
    check_true("масштаб ограничен снизу", ed->scale >= 0.25);

    int ox = ed->originX;
    editor_pan(ed, 10, 20);
    check_true("панорамирование сдвинуло вид", ed->originX == ox + 10);

    editor_destroy(ed);
    sim_destroy(sim);
}

/* Поиск элемента под точкой. */
static void test_find_at(void)
{
    printf("Редактор: поиск элемента под курсором\n");
    CircuitSim *sim = sim_create();

    sim_add_elm(sim, elm_create(ELM_RESISTOR, 100, 100, 132, 100));
    check_true("найден в точке (116,100)", sim_find_elm_at(sim, 116, 100) == 0);
    check_true("не найден далеко", sim_find_elm_at(sim, 500, 500) == -1);

    sim_destroy(sim);
}

/* Редактирование параметров компонента. */
static void test_params(void)
{
    printf("Компонент: параметры (ввод значений)\n");

    /* Резистор: один параметр — сопротивление. */
    CircuitElm *r = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    check_true("резистор: 1 параметр", elm_param_count(r) == 1);
    check_true("резистор: имя не пусто", elm_param_name(r, 0)[0] != '\0');
    elm_param_set(r, 0, 2200.0);
    check_true("резистор: значение установлено",
               elm_param_get(r, 0) == 2200.0);
    /* Неположительное сопротивление заменяется на малое. */
    elm_param_set(r, 0, -5.0);
    check_true("резистор: отрицательное отклонено",
               elm_param_get(r, 0) > 0);
    elm_destroy(r);

    /* Источник DC: напряжение и смещение. */
    CircuitElm *v = elm_create(ELM_VOLTAGE_DC, 0, 0, 0, 32);
    check_true("источник DC: 2 параметра", elm_param_count(v) == 2);
    elm_param_set(v, 0, 12.0);
    check_true("источник DC: напряжение", elm_param_get(v, 0) == 12.0);
    elm_destroy(v);

    /* Синус: амплитуда, частота, фаза. */
    CircuitElm *s = elm_create(ELM_VOLTAGE_SINE, 0, 0, 0, 32);
    check_true("синус: 3 параметра", elm_param_count(s) == 3);
    elm_param_set(s, 1, 50.0);
    check_true("синус: частота", elm_param_get(s, 1) == 50.0);
    elm_param_set(s, 1, -1.0);
    check_true("синус: отрицательная частота отклонена",
               elm_param_get(s, 1) > 0);
    elm_destroy(s);

    /* Конденсатор: ёмкость и начальное напряжение. */
    CircuitElm *c = elm_create(ELM_CAPACITOR, 0, 0, 0, 32);
    check_true("конденсатор: 2 параметра", elm_param_count(c) == 2);
    elm_destroy(c);

    /* Провод: параметров нет. */
    CircuitElm *w = elm_create(ELM_WIRE, 0, 0, 32, 0);
    check_true("провод: нет параметров", elm_param_count(w) == 0);
    elm_destroy(w);
}

/* Сохранение и загрузка через файл (stdio). */
static void test_file_roundtrip(void)
{
    printf("Файл: сохранение и загрузка схемы\n");

    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(100, 200, 100, 200));
    CircuitElm *r = elm_create(ELM_RESISTOR, 100, 100, 100, 200);
    r->params[0] = 3300.0;
    sim_add_elm(sim, r);
    CircuitElm *c = elm_create(ELM_CAPACITOR, 200, 100, 200, 200);
    c->params[0] = 2.2e-6;
    sim_add_elm(sim, c);

    /* Записать в файл. */
    char buf[8192];
    sim_serialize(sim, buf, sizeof(buf));
    const char *path = "/tmp/cvz_test.cvz";
    FILE *f = fopen(path, "wb");
    check_true("файл открыт для записи", f != NULL);
    if (f) {
        fwrite(buf, 1, strlen(buf), f);
        fclose(f);
    }

    /* Прочитать и загрузить. */
    f = fopen(path, "rb");
    check_true("файл открыт для чтения", f != NULL);
    char readbuf[8192];
    size_t got = f ? fread(readbuf, 1, sizeof(readbuf) - 1, f) : 0;
    if (f) fclose(f);
    readbuf[got] = '\0';

    CircuitSim *sim2 = sim_create();
    int rc = sim_deserialize(sim2, readbuf);
    check_true("десериализация успешна", rc == 0);
    check_true("число элементов совпадает", sim2->elmCount == sim->elmCount);

    /* Проверяем параметры после загрузки. */
    int foundR = 0, foundC = 0;
    for (int i = 0; i < sim2->elmCount; i++) {
        if (sim2->elms[i]->type == ELM_RESISTOR &&
            sim2->elms[i]->params[0] == 3300.0)
            foundR = 1;
        if (sim2->elms[i]->type == ELM_CAPACITOR &&
            sim2->elms[i]->params[0] == 2.2e-6)
            foundC = 1;
    }
    check_true("резистор восстановлен", foundR);
    check_true("конденсатор восстановлен", foundC);

    remove(path);
    sim_destroy(sim);
    sim_destroy(sim2);
}

int main(void)
{
    printf("=== Тесты редактора схемы ===\n\n");
    test_serialize_roundtrip();
    printf("\n");
    test_add();
    printf("\n");
    test_delete();
    printf("\n");
    test_move();
    printf("\n");
    test_drag_post();
    printf("\n");
    test_drag_shared_post();
    printf("\n");
    test_select_rect();
    printf("\n");
    test_rotate();
    printf("\n");
    test_undo_redo();
    printf("\n");
    test_copy_paste();
    printf("\n");
    test_zoom_pan();
    printf("\n");
    test_find_at();
    printf("\n");
    test_params();
    printf("\n");
    test_file_roundtrip();
    printf("\n");

    if (g_failures == 0) {
        printf("ВСЕ ТЕСТЫ РЕДАКТОРА ПРОЙДЕНЫ.\n");
        return 0;
    }
    printf("ПРОВАЛЕНО ТЕСТОВ: %d\n", g_failures);
    return 1;
}
