/*
 * tests/test_stress.c — стресс-тест устойчивости ядра и редактора.
 *
 * Многократно создаёт/удаляет элементы, выполняет undo/redo, копирование,
 * сериализацию и симуляцию, чтобы выявить утечки и порчу памяти. Собран
 * с AddressSanitizer в CI/Makefile-цели.
 */
#include <stdio.h>
#include <stdlib.h>

#include "core/sim.h"
#include "core/editor.h"
#include "core/serialize.h"
#include "core/scope.h"
#include "core/elements/elements.h"

int main(void)
{
    printf("=== Стресс-тест ===\n");

    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;
    Editor *ed = editor_create(sim);
    Scope *scope = scope_create();
    scope_attach_sim(scope, sim);

    /* Стартовая схема: делитель. */
    sim_add_elm(sim, ground_create(100, 200, 100, 200));
    CircuitElm *v = voltage_dc_create(100, 200, 100, 100);
    v->params[2] = 10.0;
    sim_add_elm(sim, v);
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 100, 100, 200, 100));
    sim_add_elm(sim, elm_create(ELM_RESISTOR, 200, 100, 200, 200));
    sim_add_elm(sim, wire_create(200, 200, 100, 200));
    scope_add_channel(scope, sim->elms[2], SCOPE_VOLTAGE);

    int iterations = 2000;
    for (int it = 0; it < iterations; it++) {
        /* Добавляем элемент. */
        editor_push_undo(ed);
        CircuitElm *e = elm_create(ELM_RESISTOR, 300 + (it % 100), 100,
                                   300 + (it % 100), 200);
        sim_add_elm(sim, e);
        editor_select(ed, sim->elmCount - 1, 0);

        /* Перемещаем и поворачиваем. */
        editor_move_selection(ed, 1, 0);
        editor_rotate_selection(ed);
        editor_rotate_selection(ed);
        editor_rotate_selection(ed);
        editor_rotate_selection(ed);   /* вернули в исходное */

        /* Симулируем. */
        analyze_circuit(sim);
        stamp_circuit(sim);
        run_circuit(sim);
        scope_sample(scope);

        /* Копирование/вставка. */
        editor_copy(ed);
        if ((it % 3) == 0)
            editor_paste(ed, 400, 400);

        /* Сериализация. */
        char buf[4096];
        sim_serialize(sim, buf, sizeof(buf));

        /* Undo/redo. */
        editor_undo(ed);
        editor_redo(ed);

        /* Удаляем добавленный элемент. */
        editor_delete_selection(ed);

        /* Периодически чистим целиком. */
        if ((it % 500) == 499) {
            sim_clear(sim);
            scope_detach_elm(scope, NULL);
            /* Заново наполняем схему. */
            sim_add_elm(sim, ground_create(100, 200, 100, 200));
            CircuitElm *vv = voltage_dc_create(100, 200, 100, 100);
            vv->params[2] = 10.0;
            sim_add_elm(sim, vv);
            CircuitElm *rr = elm_create(ELM_RESISTOR, 100, 100, 200, 100);
            sim_add_elm(sim, rr);
            scope_add_channel(scope, rr, SCOPE_VOLTAGE);
        }
    }

    /* Перезагрузка схемы из текста. */
    const char *text = "# test\nr 100 100 200 100 0 1000\ng 100 200 100 200 0\n";
    sim_deserialize(sim, text);
    analyze_circuit(sim);
    stamp_circuit(sim);
    run_circuit(sim);

    scope_destroy(scope);
    editor_destroy(ed);
    sim_destroy(sim);

    printf("Стресс-тест завершён без ошибок.\n");
    return 0;
}
