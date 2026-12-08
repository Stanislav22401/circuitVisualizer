/*
 * tests/test_render.c — проверка графического слоя под Windows/Wine.
 *
 * Рендерит демонстрационную схему в DIB-буфер через GDI-бэкенд и
 * сохраняет результат в BMP-файл. Служит проверкой того, что слой
 * отрисовки работает (не unit-тест в строгом смысле).
 *
 * Собирается кросс-компилятором и запускается под Wine:
 *   x86_64-w64-mingw32-gcc ... -o test_render.exe
 *   wine test_render.exe out.bmp
 */
#include <windows.h>
#include <stdio.h>

#include "core/sim.h"
#include "core/gfx.h"
#include "core/elements/elements.h"
#include "render/gfx_gdi.h"
#include "render/scene.h"

static CircuitSim *build_demo(void)
{
    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;

    sim_add_elm(sim, ground_create(400, 336, 400, 336));
    CircuitElm *v = voltage_dc_create(400, 336, 400, 240);
    v->params[2] = 10.0;
    sim_add_elm(sim, v);
    CircuitElm *r1 = elm_create(ELM_RESISTOR, 400, 240, 400, 176);
    r1->params[0] = 1000.0;
    sim_add_elm(sim, r1);
    CircuitElm *r2 = elm_create(ELM_RESISTOR, 400, 176, 400, 336);
    r2->params[0] = 1000.0;
    sim_add_elm(sim, r2);
    /* Конденсатор и диод для проверки форм. */
    sim_add_elm(sim, elm_create(ELM_CAPACITOR, 480, 176, 480, 336));
    sim_add_elm(sim, elm_create(ELM_DIODE, 560, 176, 560, 336));

    analyze_circuit(sim);
    stamp_circuit(sim);
    for (int i = 0; i < 5; i++)
        run_circuit(sim);
    for (int i = 0; i < sim->elmCount; i++)
        elm_update_dot_count(sim->elms[i], 1);
    return sim;
}

/* Сохранить DIB как BMP-файл. */
static int save_bmp(const char *path, HBITMAP bmp, HDC hdc, int w, int h)
{
    BITMAPINFOHEADER bih = {0};
    bih.biSize = sizeof(bih);
    bih.biWidth = w;
    bih.biHeight = h;          /* положительная — снизу вверх */
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;

    DWORD imgSize = (DWORD)w * h * 4;
    BYTE *bits = (BYTE *)malloc(imgSize);
    GetDIBits(hdc, bmp, 0, h, bits, (BITMAPINFO *)&bih, DIB_RGB_COLORS);

    BITMAPFILEHEADER bfh = {0};
    bfh.bfType = 0x4D42;   /* "BM" */
    bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
    bfh.bfSize = bfh.bfOffBits + imgSize;

    FILE *f = fopen(path, "wb");
    if (!f) { free(bits); return -1; }
    fwrite(&bfh, sizeof(bfh), 1, f);
    fwrite(&bih, sizeof(bih), 1, f);
    fwrite(bits, 1, imgSize, f);
    fclose(f);
    free(bits);
    return 0;
}

int main(int argc, char **argv)
{
    const char *out = (argc > 1) ? argv[1] : "render.bmp";
    int w = 640, h = 480;

    CircuitSim *sim = build_demo();

    HDC screen = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    RECT rc = { 0, 0, w, h };
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    Gfx *g = gfx_gdi_create(memDC);
    SceneView view = { 1.0, 0, 0, 16, 1, 1 };
    g->scale = view.scale;
    g->originX = view.originX;
    g->originY = view.originY;
    g->showDots = 1;
    g->colorByCurrent = 0;
    g->originX = view.originX;
    g->originY = view.originY;

    scene_draw_grid(g, &view, 0, 0, w, h);
    scene_draw_circuit(g, sim, &view);
    gfx_gdi_destroy(g);

    int rc2 = save_bmp(out, bmp, memDC, w, h);
    printf("render: %s -> %s (%s)\n", "demo", out, rc2 == 0 ? "ok" : "fail");

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screen);
    sim_destroy(sim);

    return rc2 == 0 ? 0 : 1;
}
