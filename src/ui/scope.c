/*
 * ui/scope.c — окно осциллографа.
 *
 * Разметка сверху вниз:
 *   - панель управления: «Добавить напряжение», «Добавить ток»,
 *     «Очистить данные», «Удалить каналы», поля «Диапазон, с» и «ед/дел»;
 *   - график фиксированной высоты;
 *   - список источников (checkbox «показывать» + кнопка «Удалить»),
 *     который растёт вниз и НЕ уменьшает высоту графика.
 *
 * Окно осциллографа — owned-окно (WS_EX_TOOLWINDOW), поэтому GetParent()
 * возвращает NULL; команды «Добавить …» переадресуются владельцу по
 * сохранённому hOwner (GW_OWNER).
 *
 * Данные берутся из core/scope. Горизонтальная ось — время: диапазон
 * захвата (timeRange) задаёт пользователь, число точек — ширина графика.
 */
#include "ui/scope.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "core/scope.h"
#include "core/elm.h"
#include "render/gfx_gdi.h"
#include "app.h"   /* IDM_SCOPE_ADDI / IDM_SCOPE_ADDV */

/* Цвета каналов. */
static const GfxColor CH_COLORS[SCOPE_MAX_CHANNELS] = {
    0x00C000u,  /* зелёный */
    0xC00000u,  /* красный */
    0x0000C0u,  /* синий */
    0xC08000u,  /* оранжевый */
};

/* Идентификаторы дочерних элементов управления. */
#define IDC_SC_ADDV   1
#define IDC_SC_ADDI   2
#define IDC_SC_CLEAR  3
#define IDC_SC_REMOVE 4
#define IDC_SC_UPDIV  5
#define IDC_SC_RANGE  6
#define IDC_SC_CHK(i) (100 + (i))   /* checkbox канала i */
#define IDC_SC_DEL(i) (200 + (i))   /* кнопка «Удалить» канала i */

#define TOOLBAR_ROW_H 28          /* высота одной строки панели */
#define TOOLBAR_H     (2 * TOOLBAR_ROW_H)  /* панель — две строки */
#define GRAPH_H    220   /* фиксированная высота графика */
#define ROW_H      22
#define BUTTON_PAD 30    /* горизонтальные поля в кнопках, чтобы текст не обрезался */
#define MARGIN     6

/* Состояние окна осциллографа. */
typedef struct ScopeWindow {
    Scope *scope;
    HWND   hWnd;
    HWND   hOwner;          /* окно-владелец (для переадресации команд) */
    int    clientW, clientH;
    int    fixedClientW;    /* фиксированная ширина клиентской области */
    int    cursorX;         /* позиция курсора считывания, -1 — нет */

    /* Дочерние элементы управления. */
    HWND   hAddV, hAddI, hClear, hRemove;
    HWND   hUpDivLabel, hUpDiv;
    HWND   hRangeLabel, hRange;
    HWND   hChk[SCOPE_MAX_CHANNELS];
    HWND   hDel[SCOPE_MAX_CHANNELS];
    int    shownChannels;   /* сколько строк построено (-1 — ещё не строили) */
} ScopeWindow;

#define SCOPE_WNDCLASS L"CircuitVisualizerScopeWnd"

static LRESULT CALLBACK ScopeWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* Ширина строки в пикселях системным шрифтом (тот же, что у кнопок). */
static int text_w(const wchar_t *s)
{
    HDC dc = GetDC(NULL);
    HFONT of = (HFONT)SelectObject(dc, GetStockObject(SYSTEM_FONT));
    SIZE sz;
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, of);
    ReleaseDC(NULL, dc);
    return sz.cx;
}

/* Красивый шаг сетки (прогрессия 1-2-5, как multa в circuitjs1). */
static double nice_step(double target)
{
    if (target <= 0)
        return 1.0;
    double e = 1.0;
    while (e * 10 <= target) e *= 10;
    while (e > target) e /= 10;
    double m = target / e;
    double n;
    if (m < 1.5) n = 1;
    else if (m < 3.5) n = 2;
    else if (m < 7.5) n = 5;
    else n = 10;
    return n * e;
}

/* Единица измерения канала (широкая строка для UI). */
static const wchar_t *ch_unit_w(const ScopeChannel *ch)
{
    return ch->signal == SCOPE_CURRENT ? L"A" : L"V";
}

/* Единица измерения канала (узкая строка для отрисовки через Gfx). */
static const char *ch_unit(const ScopeChannel *ch)
{
    return ch->signal == SCOPE_CURRENT ? "A" : "V";
}

/* Начало списка источников (под графиком фиксированной высоты). */
static int sources_top(const ScopeWindow *sw)
{
    (void)sw;
    return TOOLBAR_H + GRAPH_H + 4;
}

/* Желаемая высота клиентской области: панель + график + строки источников. */
static int desired_client_h(const ScopeWindow *sw)
{
    int rows = sw->scope->channelCount;
    return sources_top(sw) + rows * ROW_H + 6;
}

/* Подогнать высоту окна под число источников (ширина фиксирована). */
static void scope_fit_height(ScopeWindow *sw)
{
    RECT cr = { 0, 0, sw->fixedClientW, desired_client_h(sw) };
    AdjustWindowRectEx(&cr, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME, FALSE,
                       WS_EX_TOOLWINDOW);
    int w = cr.right - cr.left;
    int h = cr.bottom - cr.top;
    RECT r;
    GetWindowRect(sw->hWnd, &r);
    if ((r.right - r.left) == w && (r.bottom - r.top) == h)
        return;   /* уже нужного размера — не трогаем */
    SetWindowPos(sw->hWnd, NULL, r.left, r.top, w, h,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

/* Создать/пересоздать дочерние элементы управления под текущее число
 * каналов. Вызывается при изменении числа каналов и при создании окна. */
static void scope_sync_controls(ScopeWindow *sw)
{
    Scope *sc = sw->scope;

    if (sw->shownChannels != sc->channelCount) {
        for (int i = 0; i < SCOPE_MAX_CHANNELS; i++) {
            if (sw->hChk[i]) { DestroyWindow(sw->hChk[i]); sw->hChk[i] = NULL; }
            if (sw->hDel[i]) { DestroyWindow(sw->hDel[i]); sw->hDel[i] = NULL; }
        }
        for (int i = 0; i < sc->channelCount; i++) {
            wchar_t label[128];
            const char *tn = elm_type_name(sc->ch[i].elm ? sc->ch[i].elm->type : 0);
            wchar_t wtn[64];
            MultiByteToWideChar(CP_UTF8, 0, tn, -1, wtn, 64);
            swprintf(label, 128, L"CH%d: %ls (%ls)", i + 1, wtn,
                     ch_unit_w(&sc->ch[i]));
            sw->hChk[i] = CreateWindowExW(0, L"BUTTON", label,
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                0, 0, 10, 10, sw->hWnd, (HMENU)(INT_PTR)IDC_SC_CHK(i),
                GetModuleHandleW(NULL), NULL);
            sw->hDel[i] = CreateWindowExW(0, L"BUTTON", L"Удалить",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                0, 0, 10, 10, sw->hWnd, (HMENU)(INT_PTR)IDC_SC_DEL(i),
                GetModuleHandleW(NULL), NULL);
        }
        sw->shownChannels = sc->channelCount;
    }

    for (int i = 0; i < sc->channelCount; i++) {
        if (sw->hChk[i])
            SendMessageW(sw->hChk[i], BM_SETCHECK,
                scope_channel_visible(sc, i) ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

/* Ширины колонок панели (одинаковые для обеих строк): кнопка1, кнопка2,
 * ширина подписи. Считаются как максимум по двум строкам, чтобы элементы
 * находились ровно друг под другом. */
static void toolbar_columns(int *c1, int *c2, int *lblw)
{
    int b1 = text_w(L"Добавить напряжение");
    int t = text_w(L"Добавить ток");
    if (t > b1) b1 = t;
    *c1 = b1 + BUTTON_PAD;

    int b2 = text_w(L"Очистить данные");
    t = text_w(L"Удалить каналы");
    if (t > b2) b2 = t;
    *c2 = b2 + BUTTON_PAD;

    int lw = text_w(L"Диапазон, с:");
    t = text_w(L"ед/дел:");
    if (t > lw) lw = t;
    *lblw = lw + 6;
}

/* Ширина клиентской области: ровно по правому краю полей ввода. */
static int toolbar_width(void)
{
    int c1, c2, lblw;
    toolbar_columns(&c1, &c2, &lblw);
    /* Правый край поля = MARGIN + c1 + MARGIN + c2 + MARGIN + 6 + lblw + 90. */
    return MARGIN + c1 + MARGIN + c2 + MARGIN + 6 + lblw + 90;
}

/* Разложить одну строку панели: кнопка1 | кнопка2 | подпись+поле.
 * Ширины колонок задаются снаружи — одинаковы для обеих строк. Поле
 * тянется до правого края за вычетом отступа MARGIN. */
static void layout_toolbar_row(HWND hB1, HWND hB2, HWND hLbl, HWND hEdit,
                               int c1, int c2, int lblw, const wchar_t *lbl,
                               int clientW, int y, int bh)
{
    int x = MARGIN;
    MoveWindow(hB1, x, y, c1, bh, TRUE);
    x += c1 + MARGIN;
    MoveWindow(hB2, x, y, c2, bh, TRUE);
    x += c2 + MARGIN + 6;
    MoveWindow(hLbl, x, y + 4, text_w(lbl) + 4, bh, TRUE);
    x += lblw;
    int ew = clientW - x - MARGIN;   /* правый отступ = MARGIN, как слева */
    if (ew < 40) ew = 40;
    MoveWindow(hEdit, x, y, ew, bh, TRUE);
}

/* Разложить элементы управления по текущему размеру окна. */
static void scope_layout(ScopeWindow *sw)
{
    Scope *sc = sw->scope;
    int bh = TOOLBAR_ROW_H - 8;
    int y1 = 4;
    int y2 = 4 + TOOLBAR_ROW_H;

    int c1, c2, lblw;
    toolbar_columns(&c1, &c2, &lblw);

    /* Ряд 1: Добавить напряжение | Очистить данные | Диапазон, с: */
    layout_toolbar_row(sw->hAddV, sw->hClear, sw->hRangeLabel, sw->hRange,
                       c1, c2, lblw, L"Диапазон, с:", sw->clientW, y1, bh);
    /* Ряд 2: Добавить ток | Удалить каналы | ед/дел: */
    layout_toolbar_row(sw->hAddI, sw->hRemove, sw->hUpDivLabel, sw->hUpDiv,
                       c1, c2, lblw, L"ед/дел:", sw->clientW, y2, bh);

    /* Строки источников — под графиком. */
    int ry = sources_top(sw);
    for (int i = 0; i < sc->channelCount; i++) {
        int delw = text_w(L"Удалить") + BUTTON_PAD;
        int chkw = sw->clientW - delw - 24;
        if (chkw < 60) chkw = 60;
        MoveWindow(sw->hChk[i], 8, ry + 2, chkw, ROW_H - 4, TRUE);
        MoveWindow(sw->hDel[i], sw->clientW - delw - 8, ry + 1, delw, ROW_H - 2, TRUE);
        ry += ROW_H;
    }
}

static void scope_create_controls(ScopeWindow *sw)
{
    HINSTANCE hInst = GetModuleHandleW(NULL);
    sw->hAddV   = CreateWindowExW(0, L"BUTTON", L"Добавить напряжение",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10,
        sw->hWnd, (HMENU)(INT_PTR)IDC_SC_ADDV, hInst, NULL);
    sw->hAddI   = CreateWindowExW(0, L"BUTTON", L"Добавить ток",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10,
        sw->hWnd, (HMENU)(INT_PTR)IDC_SC_ADDI, hInst, NULL);
    sw->hClear  = CreateWindowExW(0, L"BUTTON", L"Очистить данные",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10,
        sw->hWnd, (HMENU)(INT_PTR)IDC_SC_CLEAR, hInst, NULL);
    sw->hRemove = CreateWindowExW(0, L"BUTTON", L"Удалить каналы",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10,
        sw->hWnd, (HMENU)(INT_PTR)IDC_SC_REMOVE, hInst, NULL);
    sw->hRangeLabel = CreateWindowExW(0, L"STATIC", L"Диапазон, с:",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
        sw->hWnd, NULL, hInst, NULL);
    sw->hRange = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        0, 0, 10, 10, sw->hWnd, (HMENU)(INT_PTR)IDC_SC_RANGE, hInst, NULL);
    sw->hUpDivLabel = CreateWindowExW(0, L"STATIC", L"ед/дел:",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
        sw->hWnd, NULL, hInst, NULL);
    sw->hUpDiv = CreateWindowExW(0, L"EDIT", L"5",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        0, 0, 10, 10, sw->hWnd, (HMENU)(INT_PTR)IDC_SC_UPDIV, hInst, NULL);

    wchar_t buf[64];
    swprintf(buf, 64, L"%.6g", scope_units_per_div(sw->scope));
    SetWindowTextW(sw->hUpDiv, buf);
    swprintf(buf, 64, L"%.6g", scope_time_range(sw->scope));
    SetWindowTextW(sw->hRange, buf);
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

    /* График — от левого края до правого, фиксированной высоты. */
    int gx = 4;
    int gy = TOOLBAR_H;
    int gw = sw->clientW - gx - 4;
    int gh = GRAPH_H - 8;
    if (gw < 20 || gh < 20) {
        gfx_gdi_destroy(g);
        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
        return;
    }

    Scope *sc = sw->scope;
    int chans = sc->channelCount;

    /* Сообщаем модели ширину графика (число точек по горизонтали). */
    scope_set_view_points(sc, gw);

    /* Сколько точек влезает по ширине. */
    int n = gw;
    if (chans > 0 && n > sc->ch[0].count)
        n = sc->ch[0].count;

    /* Цена деления по вертикали — ручная (по умолчанию 5). */
    double vDiv = scope_units_per_div(sc);
    if (vDiv <= 0)
        vDiv = 5.0;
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
    double winTime = scope_time_range(sc);     /* диапазон захвата, с */
    double tDiv = nice_step(winTime / 10.0);
    int nDivs = (tDiv > 0) ? (int)(winTime / tDiv) : 0;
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

    /* Сигналы: полоса min..max на каждый пиксель (только видимые). */
    for (int c = 0; c < chans; c++) {
        if (!scope_channel_visible(sc, c))
            continue;
        g->setColor(g, CH_COLORS[c % SCOPE_MAX_CHANNELS]);
        g->setLineWidth(g, 1.0);
        for (int k = 0; k < n; k++) {
            double t, lo, hi;
            scope_point(sc, c, k, &t, &lo, &hi);   /* k=0 — свежая */
            int px = gx + gw - 1 - k;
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
                if (!scope_channel_visible(sc, c))
                    continue;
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
        sw->hOwner = GetWindow(hWnd, GW_OWNER);   /* родитель через владельца */
        sw->fixedClientW = toolbar_width();
        sw->clientW = sw->fixedClientW;
        sw->clientH = desired_client_h(sw);
        sw->cursorX = -1;
        sw->shownChannels = -1;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)sw);
        scope_create_controls(sw);
        scope_sync_controls(sw);
        scope_layout(sw);
        scope_fit_height(sw);
        return 0;
    }
    case WM_SIZE:
        if (sw) {
            sw->clientW = LOWORD(lParam);
            sw->clientH = HIWORD(lParam);
            scope_layout(sw);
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
    case WM_MOUSEWHEEL:
        if (sw && sw->scope) {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            double tr = scope_time_range(sw->scope);
            tr = (delta > 0) ? tr / 2.0 : tr * 2.0;
            if (tr < 1e-9) tr = 1e-9;
            scope_set_time_range(sw->scope, tr);
            wchar_t buf[64];
            swprintf(buf, 64, L"%.6g", tr);
            SetWindowTextW(sw->hRange, buf);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (!sw)
            break;
        if (id == IDC_SC_ADDV || id == IDC_SC_ADDI) {
            /* Переадресуем владельцу: выделение хранится там. */
            if (sw->hOwner)
                SendMessageW(sw->hOwner, WM_COMMAND,
                             (id == IDC_SC_ADDI) ? IDM_SCOPE_ADDI : IDM_SCOPE_ADDV,
                             0);
            return 0;
        }
        if (id == IDC_SC_CLEAR) {
            scope_clear(sw->scope);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        if (id == IDC_SC_REMOVE) {
            while (sw->scope->channelCount > 0)
                scope_remove_channel(sw->scope, 0);
            scope_sync_controls(sw);
            scope_layout(sw);
            scope_fit_height(sw);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        if (id == IDC_SC_RANGE && code == EN_CHANGE) {
            wchar_t buf[64];
            GetWindowTextW(sw->hRange, buf, 64);
            for (wchar_t *p = buf; *p; p++) if (*p == L',') *p = L'.';
            double v = wcstod(buf, NULL);
            if (v > 0)
                scope_set_time_range(sw->scope, v);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        if (id == IDC_SC_UPDIV && code == EN_CHANGE) {
            wchar_t buf[64];
            GetWindowTextW(sw->hUpDiv, buf, 64);
            for (wchar_t *p = buf; *p; p++) if (*p == L',') *p = L'.';
            double v = wcstod(buf, NULL);
            if (v > 0)
                scope_set_units_per_div(sw->scope, v);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        if (id >= IDC_SC_CHK(0) && id < IDC_SC_CHK(0) + SCOPE_MAX_CHANNELS) {
            int i = id - IDC_SC_CHK(0);
            int on = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED);
            scope_set_channel_visible(sw->scope, i, on);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        if (id >= IDC_SC_DEL(0) && id < IDC_SC_DEL(0) + SCOPE_MAX_CHANNELS) {
            int i = id - IDC_SC_DEL(0);
            scope_remove_channel(sw->scope, i);
            scope_sync_controls(sw);
            scope_layout(sw);
            scope_fit_height(sw);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }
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
    /* Ширину вычислим после создания (зависит от шрифта); создаём окно
     * без рамки изменения размера (WS_THICKFRAME убран). */
    HWND hWnd = CreateWindowExW(
        WS_EX_TOOLWINDOW, SCOPE_WNDCLASS, L"Осциллограф",
        (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX) | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 700, 460,
        hParent, NULL, hInstance, scope);
    return hWnd;
}

void scope_window_refresh(HWND hScope)
{
    if (!hScope || !IsWindowVisible(hScope))
        return;
    ScopeWindow *sw = (ScopeWindow *)GetWindowLongPtrW(hScope, GWLP_USERDATA);
    if (sw) {
        /* Число каналов могло измениться (из меню главного окна). */
        scope_sync_controls(sw);
        scope_layout(sw);
        scope_fit_height(sw);
    }
    InvalidateRect(hScope, NULL, FALSE);
}
