/*
 * ui/scope.c — окно осциллографа.
 *
 * Отдельное окно, рисует графики сигналов выбранных элементов.
 * Данные берутся из core/scope (модель). Перерисовывается главным
 * окном на каждом кадре симуляции.
 */
#include "ui/scope.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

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
    int pad = 40;
    int gx = pad, gy = 10;
    int gw = sw->clientW - pad - 10;
    int gh = sw->clientH - gy - 30;
    if (gw < 10 || gh < 10) {
        gfx_gdi_destroy(g);
        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
        return;
    }

    /* Рамка и сетка. */
    g->setColor(g, GFX_GRAY);
    g->drawRect(g, gx, gy, gw, gh);
    g->setColor(g, GFX_LIGHT_GRAY);
    for (int i = 1; i < 10; i++) {
        int x = gx + gw * i / 10;
        g->drawLine(g, x, gy, x, gy + gh);
    }
    for (int i = 1; i < 8; i++) {
        int y = gy + gh * i / 8;
        g->drawLine(g, gx, y, gx + gw, y);
    }

    /* Сколько выборок влезает по ширине. */
    int n = gw;
    if (n > SCOPE_BUF_SIZE)
        n = SCOPE_BUF_SIZE;

    for (int c = 0; c < sw->scope->channelCount; c++) {
        double mn, mx;
        scope_range(sw->scope, c, n, &mn, &mx);
        /* Автомасштаб с запасом и защита от нулевого диапазона. */
        if (mx - mn < 1e-9) { mn -= 1.0; mx += 1.0; }
        double span = mx - mn;
        double pad2 = span * 0.1;
        mn -= pad2; mx += pad2;
        span = mx - mn;

        g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
        g->setLineWidth(g, 1.5);

        Point prev;
        int havePrev = 0;
        for (int k = 0; k < n; k++) {
            double v = scope_get(sw->scope, c, n - 1 - k);
            int px = gx + k * gw / n;
            int py = gy + gh - (int)((v - mn) / span * gh);
            if (py < gy) py = gy;
            if (py > gy + gh) py = gy + gh;
            if (havePrev)
                g->drawLine(g, prev.x, prev.y, px, py);
            prev.x = px; prev.y = py;
            havePrev = 1;
        }
    }

    /* Курсор считывания. */
    if (sw->cursorX >= gx && sw->cursorX <= gx + gw) {
        g->setColor(g, GFX_BLACK);
        g->drawLine(g, sw->cursorX, gy, sw->cursorX, gy + gh);
    }

    /* Подписи. */
    g->setColor(g, GFX_BLACK);
    g->setFont(g, 11, 0);
    for (int c = 0; c < sw->scope->channelCount; c++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "CH%d: %.4g", c + 1,
                 scope_get(sw->scope, c, 0));
        g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
        g->drawString(g, buf, 5, 20 + c * 14);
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
