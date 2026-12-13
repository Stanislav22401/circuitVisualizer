/*
 * tests/test_scope_render.c — рендер осциллографа в BMP (Windows/Wine).
 *
 * Заполняет модель Scope синусоидой и сохраняет отрисованное окно
 * в файл для визуальной проверки. Запуск:
 *   wine test_scope_render.exe out.bmp
 */
#include <windows.h>
#include <stdio.h>
#include <math.h>

#include "core/sim.h"
#include "core/scope.h"
#include "core/gfx.h"
#include "core/elements/elements.h"

/* Копия логики отрисовки из ui/scope.c (для теста без окна). */
static void render_scope(HDC hdc, Scope *scope, int w, int h, const char *path);

#include "render/gfx_gdi.h"

static int save_bmp(const char *path, HBITMAP bmp, HDC hdc, int w, int h)
{
    BITMAPINFOHEADER bih = {0};
    bih.biSize = sizeof(bih);
    bih.biWidth = w;
    bih.biHeight = h;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;

    DWORD imgSize = (DWORD)w * h * 4;
    BYTE *bits = (BYTE *)malloc(imgSize);
    GetDIBits(hdc, bmp, 0, h, bits, (BITMAPINFO *)&bih, DIB_RGB_COLORS);

    BITMAPFILEHEADER bfh = {0};
    bfh.bfType = 0x4D42;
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
    const char *out = (argc > 1) ? argv[1] : "scope.bmp";
    int w = 640, h = 300;

    /* Модель: резистор, напряжение которого меняется по синусоиде. */
    CircuitSim *sim = sim_create();
    CircuitElm *r = elm_create(ELM_RESISTOR, 0, 0, 32, 0);
    sim_add_elm(sim, r);

    Scope *scope = scope_create();
    scope_attach_sim(scope, sim);
    scope_add_channel(scope, r, SCOPE_VOLTAGE);

    double dt = scope_time_range(scope) / scope->viewPoints;
    for (int i = 0; i < 600; i++) {
        sim->t = i * dt;
        r->volts[0] = 5.0 * sin(i * 0.15);
        r->volts[1] = 0.0;
        scope_sample(scope);
    }

    HDC screen = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    render_scope(memDC, scope, w, h, out);

    int rc = save_bmp(out, bmp, memDC, w, h);
    printf("scope render -> %s (%s)\n", out, rc == 0 ? "ok" : "fail");

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screen);
    scope_destroy(scope);
    sim_destroy(sim);
    return rc == 0 ? 0 : 1;
}

/* Реализация отрисовки (дублирует ui/scope.c для теста). */
static const GfxColor CH_COLORS[4] = { 0x00C000u, 0xC00000u, 0x0000C0u, 0xC08000u };

static void render_scope(HDC hdc, Scope *scope, int w, int h, const char *path)
{
    (void)path;
    RECT rc = { 0, 0, w, h };
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    Gfx *g = gfx_gdi_create(hdc);
    int pad = 40, gx = pad, gy = 10, gw = w - pad - 10, gh = h - gy - 30;

    g->setColor(g, GFX_GRAY);
    g->drawRect(g, gx, gy, gw, gh);
    g->setColor(g, GFX_LIGHT_GRAY);
    for (int i = 1; i < 10; i++)
        g->drawLine(g, gx + gw * i / 10, gy, gx + gw * i / 10, gy + gh);

    int n = gw; if (n > scope_point_count(scope, 0)) n = scope_point_count(scope, 0);
    for (int c = 0; c < scope->channelCount; c++) {
        double mn, mx;
        scope_range(scope, c, n, &mn, &mx);
        if (mx - mn < 1e-9) { mn -= 1.0; mx += 1.0; }
        double span = (mx - mn) * 1.2;
        mn -= (span - (mx - mn)) / 2;
        g->setColor(g, CH_COLORS[c % 4]);
        g->setLineWidth(g, 1.5);
        int havePrev = 0, px = 0, py = 0;
        for (int k = 0; k < n; k++) {
            double t, lo, hi;
            scope_point(scope, c, n - 1 - k, &t, &lo, &hi);
            double v = (lo + hi) * 0.5;
            int cx = gx + k * gw / n;
            int cy = gy + gh - (int)((v - mn) / span * gh);
            if (cy < gy) cy = gy;
            if (cy > gy + gh) cy = gy + gh;
            if (havePrev) g->drawLine(g, px, py, cx, cy);
            px = cx; py = cy; havePrev = 1;
        }
    }
    gfx_gdi_destroy(g);
}
