/*
 * tests/test_file_io.c — проверка файлового ввода-вывода под Windows/Wine.
 *
 * Сохраняет схему в файл и загружает обратно через io/file.c, минуя
 * диалоги (путь задаётся напрямую). Запускается под Wine:
 *   wine test_file_io.exe
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "core/sim.h"
#include "core/elements/elements.h"
#include "io/file.h"

int main(void)
{
    int failures = 0;

    CircuitSim *sim = sim_create();
    sim_add_elm(sim, ground_create(100, 200, 100, 200));
    CircuitElm *r = elm_create(ELM_RESISTOR, 100, 100, 100, 200);
    r->params[0] = 4700.0;
    sim_add_elm(sim, r);
    CircuitElm *v = voltage_dc_create(200, 200, 200, 100);
    v->params[2] = 9.0;
    sim_add_elm(sim, v);

    Document doc = {0};
    wcscpy(doc.path, L"test_io_out.cvz");
    doc.modified = 1;

    if (file_save(sim, &doc) == 0) {
        printf("  [ OK ] сохранение в файл\n");
        if (doc.modified == 0)
            printf("  [ OK ] флаг изменений сброшен\n");
        else { printf("  [FAIL] флаг изменений\n"); failures++; }
    } else {
        printf("  [FAIL] сохранение в файл\n");
        failures++;
    }

    CircuitSim *sim2 = sim_create();
    Document doc2 = {0};
    wcscpy(doc2.path, L"test_io_out.cvz");
    if (file_load(sim2, &doc2) == 0) {
        printf("  [ OK ] загрузка из файла\n");
        if (sim2->elmCount == sim->elmCount)
            printf("  [ OK ] число элементов совпадает (%d)\n", sim2->elmCount);
        else { printf("  [FAIL] число элементов\n"); failures++; }

        int found = 0;
        for (int i = 0; i < sim2->elmCount; i++)
            if (sim2->elms[i]->type == ELM_RESISTOR &&
                sim2->elms[i]->params[0] == 4700.0)
                found = 1;
        if (found)
            printf("  [ OK ] параметры восстановлены\n");
        else { printf("  [FAIL] параметры\n"); failures++; }
    } else {
        printf("  [FAIL] загрузка из файла\n");
        failures++;
    }

    /* Буфер обмена: запись и чтение. */
    const char *sample = "r 10 20 30 40 0 1000\n";
    if (clipboard_set_text(NULL, sample) == 0) {
        char got[256];
        int n = clipboard_get_text(NULL, got, sizeof(got));
        if (n > 0 && strcmp(got, sample) == 0)
            printf("  [ OK ] буфер обмена (запись/чтение)\n");
        else { printf("  [FAIL] буфер обмена\n"); failures++; }
    } else {
        printf("  [SKIP] буфер обмена недоступен\n");
    }

    remove("test_io_out.cvz");
    sim_destroy(sim);
    sim_destroy(sim2);

    if (failures == 0) {
        printf("ФАЙЛОВЫЙ ВВОД-ВЫВОД: OK\n");
        return 0;
    }
    printf("ФАЙЛОВЫЙ ВВОД-ВЫВОД: ПРОВАЛЕНО %d\n", failures);
    return 1;
}
