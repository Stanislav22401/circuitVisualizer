/*
 * ui/scope.c — окно осциллографа.
 *
 * Отдельное окно, рисует графики сигналов выбранных элементов.
 * Данные берутся из core/scope (модель). Горизонтальная ось — время
 * (как в circuitjs1): точка = интервал sampleDt, для каждой точки
 * хранятся min/max, поэтому быстрые сигналы рисуются вертикальной
 * полосой, а не зигзагом. Перерисовывается главным окном на каждом кадре.
 */
#include "ui/scope.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "core/scope.h"
#include "render/gfx_gdi.h"

/* Цвета каналов. */
static const GfxColor CH_COLORS[SCOPE_MAX_CHANNELS] = {
    0x00C000u,  /* зелёный */
    0xC00000u,  /* красный */
    0x0000C0u,  /* синий */
    0xC08000u,  /* оранжевый */
};

/* Состояние окна осциллографа. */
typedef struct ScopeWindow {
    Scope *scope;
    HWND   hWnd;
    int    clientW, clientH;
    int    cursorX;      /* позиция курсора считывания, -1 — нет */
} ScopeWindow;

#define SCOPE_WNDCLASS L"CircuitVisualizerScopeWnd"

static LRESULT CALLBACK ScopeWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* Красивый шаг сетки (прогрессия 1-2-5, как multa в circuitjs1). */
static double nice_step(double target)
{
    if (target <= 0)
        return 1.0;
    double e = 1.0;
    while (e * 10 <= target) e *= 10;
    while (e > target) e /= 10;
    /* e — мантисса в [1,10). Округляем к 1/2/5/10. */
    double m = target / e;
    double n;
    if (m < 1.5) n = 1;
    else if (m < 3.5) n = 2;
    else if (m < 7.5) n = 5;
    else n = 10;
    return n * e;
}

/* Автомасштаб по степени двойки: подобрать «круглую» цену деления >= max. */
static double nice_scale(double maxAbs)
{
    if (maxAbs <= 0)
        return 1.0;
    double e = 1.0;
    while (e * 10 <= maxAbs) e *= 10;
    while (e > maxAbs) e /= 10;
    double m = maxAbs / e;
    double n;
    if (m <= 1.0) n = 1;
    else if (m <= 2.0) n = 2;
    else if (m <= 5.0) n = 5;
    else n = 10;
    return n * e;
}

/* Единица измерения канала. */
static const char *ch_unit(const ScopeChannel *ch)
{
    return ch->signal == SCOPE_CURRENT ? "A" : "V";
}

static void scope_render(HDC hdc, ScopeWindow *sw)
{
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, sw->clientW, sw->clientH);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    RECT rc = { 0, 0, sw->clientW, sw->clientH };
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    Gfx *g = gfx_gdi_create(memDC);

    /* Поле графика. */
    int pad = 48;
    int gx = pad, gy = 10;
    int gw = sw->clientW - pad - 10;
    int gh = sw->clientH - gy - 30;
    if (gw < 20 || gh < 20) {
        gfx_gdi_destroy(g);
        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
        return;
    }

    Scope *sc = sw->scope;
    int chans = sc->channelCount;

    /* Сколько точек влезает по ширине (по одной на пиксель). */
    int n = gw;
    if (chans > 0 && n > sc->ch[0].count)
        n = sc->ch[0].count;

    /* Общий масштаб по модулю максимума среди каналов. */
    double maxAbs = 0;
    for (int c = 0; c < chans; c++) {
        double mn, mx;
        scope_range(sc, c, n, &mn, &mx);
        if (fabs(mn) > maxAbs) maxAbs = fabs(mn);
        if (fabs(mx) > maxAbs) maxAbs = fabs(mx);
    }
    if (maxAbs < 1e-12)
        maxAbs = 1.0;
    double vDiv = nice_scale(maxAbs * 1.1);   /* цена деления по вертикали */
    double gridMax = vDiv * 4.0;               /* 4 деления вверх от центра */

    /* Сетка: 4 деления от центра вверх и вниз. */
    g->setColor(g, GFX_LIGHT_GRAY);
    for (int i = -4; i <= 4; i++) {
        int y = gy + gh / 2 - (int)(i * vDiv / gridMax * (gh / 2));
        g->drawLine(g, gx, y, gx + gw, y);
    }
    /* Ноль — поярче. */
    g->setColor(g, GFX_GRAY);
    g->drawLine(g, gx, gy + gh / 2, gx + gw, gy + gh / 2);

    /* Вертикальные линии — по «круглым» шагам времени. */
    double sampleDt = 0;
    if (sc->sim && sc->sim->maxTimeStep > 0)
        sampleDt = sc->sim->maxTimeStep * sc->plotSpeed;
    double winTime = sampleDt * gw;            /* длительность окна, с */
    double tDiv = nice_step(winTime / 10.0);
    int nDivs = (int)(winTime / tDiv);
    if (nDivs > 0 && nDivs < 200) {
        g->setColor(g, GFX_LIGHT_GRAY);
        for (int i = 1; i <= nDivs; i++) {
            int x = gx + gw - (int)((double)i * tDiv / winTime * gw);
            g->drawLine(g, x, gy, x, gy + gh);
        }
    }

    /* Рамка. */
    g->setColor(g, GFX_GRAY);
    g->drawRect(g, gx, gy, gw, gh);

    /* Сигналы: полоса min..max на каждый пиксель. */
    for (int c = 0; c < chans; c++) {
        g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
        g->setLineWidth(g, 1.0);
        for (int k = 0; k < n; k++) {
            double t, lo, hi;
            scope_point(sc, c, k, &t, &lo, &hi);   /* k=0 — свежая */
            int px = gx + gw - 1 - (int)((double)k * gw / (gw > 0 ? gw : 1));
            int yhi = gy + gh / 2 - (int)(hi / gridMax * (gh / 2));
            int ylo = gy + gh / 2 - (int)(lo / gridMax * (gh / 2));
            if (yhi < gy) yhi = gy;
            if (yhi > gy + gh) yhi = gy + gh;
            if (ylo < gy) ylo = gy;
            if (ylo > gy + gh) ylo = gy + gh;
            if (yhi == ylo)
                g->drawLine(g, px, yhi, px, yhi + 1);
            else
                g->drawLine(g, px, yhi, px, ylo);
        }
    }

    /* Курсор считывания: время и значения. */
    if (sw->cursorX >= gx && sw->cursorX <= gx + gw) {
        g->setColor(g, GFX_BLACK);
        g->drawLine(g, sw->cursorX, gy, sw->cursorX, gy + gh);

        int k = gx + gw - 1 - sw->cursorX;   /* назад от свежей точки */
        if (k >= 0 && k < n) {
            char buf[128];
            g->setFont(g, 11, 0);
            int line = 0;
            for (int c = 0; c < chans; c++) {
                double t, lo, hi;
                scope_point(sc, c, k, &t, &lo, &hi);
                snprintf(buf, sizeof(buf), "t=%.4g с  CH%d=%.4g %s",
                         t, c + 1, hi, ch_unit(&sc->ch[c]));
                g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
                g->drawString(g, buf, gx + 4, gy + 14 + line * 13);
                line++;
            }
        }
    }

    /* Подписи: канал и текущее значение; цена деления. */
    g->setFont(g, 11, 0);
    g->setColor(g, GFX_BLACK);
    {
        char buf[96];
        snprintf(buf, sizeof(buf), "%.4g ед/дел", vDiv);
        g->drawString(g, buf, 4, gy + 10);
        snprintf(buf, sizeof(buf), "окно %.4g с", winTime);
        g->drawString(g, buf, 4, gy + gh - 4);
    }
    for (int c = 0; c < chans; c++) {
        char buf[96];
        double t, lo, hi;
        scope_point(sc, c, 0, &t, &lo, &hi);
        snprintf(buf, sizeof(buf), "CH%d: %.4g %s", c + 1, hi, ch_unit(&sc->ch[c]));
        g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
        g->drawString(g, buf, gx + 4, gy + gh - 4 - (chans - 1 - c) * 13);
    }

    gfx_gdi_destroy(g);
    BitBlt(hdc, 0, 0, sw->clientW, sw->clientH, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

static LRESULT CALLBACK ScopeWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    ScopeWindow *sw = (ScopeWindow *)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lParam;
        sw = (ScopeWindow *)calloc(1, sizeof(ScopeWindow));
        sw->scope = (Scope *)cs->lpCreateParams;
        sw->hWnd = hWnd;
        sw->clientW = 640;
        sw->clientH = 300;
        sw->cursorX = -1;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)sw);
        return 0;
    }
    case WM_SIZE:
        if (sw) {
            sw->clientW = LOWORD(lParam);
            sw->clientH = HIWORD(lParam);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        if (sw)
            scope_render(hdc, sw);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (sw) {
            sw->cursorX = LOWORD(lParam);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (sw) {
            sw->cursorX = -1;
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        /* Клик по краю — изменить длину окна (скорость развёртки). */
        if (sw && sw->scope) {
            int mx = LOWORD(lParam);
            if (mx < sw->clientW / 2)
                scope_set_plot_speed(sw->scope, scope_plot_speed(sw->scope) / 2);
            else
                scope_set_plot_speed(sw->scope, scope_plot_speed(sw->scope) * 2);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (sw && sw->scope) {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int sp = scope_plot_speed(sw->scope);
            sp = (delta > 0) ? sp * 2 : sp / 2;
            scope_set_plot_speed(sw->scope, sp);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        /* Скрываем, не уничтожаем (данные принадлежат главному окну). */
        ShowWindow(hWnd, SW_HIDE);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int scope_window_register(HINSTANCE hInstance)
{
    WNDCLASSEXW wc = {0};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = ScopeWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = SCOPE_WNDCLASS;
    return (int)RegisterClassExW(&wc);
}

HWND scope_window_create(HINSTANCE hInstance, HWND hParent, Scope *scope)
{
    HWND hWnd = CreateWindowExW(
        WS_EX_TOOLWINDOW, SCOPE_WNDCLASS, L"Осциллограф",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 300,
        hParent, NULL, hInstance, scope);
    return hWnd;
}

void scope_window_refresh(HWND hScope)
{
    if (hScope && IsWindowVisible(hScope))
        InvalidateRect(hScope, NULL, FALSE);
}
