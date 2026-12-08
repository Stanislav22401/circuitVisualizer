/*
 * ui/window.c — регистрация класса главного окна, создание окна
 * и обработка оконных сообщений.
 *
 * На этапе 5 окно отображает тестовую схему с сеткой через GDI
 * (двойная буферизация для устранения мерцания).
 */
#include "app.h"

#include <stdlib.h>

#include "core/sim.h"
#include "core/gfx.h"
#include "core/elements/elements.h"
#include "render/gfx_gdi.h"
#include "render/scene.h"

/* Состояние приложения (на этапе 5 — единственная схема). */
typedef struct AppState {
    CircuitSim *sim;
    SceneView   view;
    int         clientW, clientH;
} AppState;

static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* Создать демонстрационную схему (делитель напряжения). */
static CircuitSim *create_demo_circuit(void)
{
    CircuitSim *sim = sim_create();
    sim->adjustTimeStep = 1;

    /*
     * Горизонтальный делитель:
     *   V=10В (200,300)->(200,200) [+ сверху]
     *   R1=1к (200,200)->(300,200)
     *   R2=1к (300,200)->(300,300)
     *   земля (200,300), провод (300,300)->(200,300)
     *   параллельно: конденсатор (400,200)->(400,300), диод (480,200)->(480,300)
     */
    sim_add_elm(sim, ground_create(200, 300, 200, 300));
    CircuitElm *v = voltage_dc_create(200, 300, 200, 200);
    v->params[2] = 10.0;
    sim_add_elm(sim, v);
    CircuitElm *r1 = elm_create(ELM_RESISTOR, 200, 200, 300, 200);
    r1->params[0] = 1000.0;
    sim_add_elm(sim, r1);
    CircuitElm *r2 = elm_create(ELM_RESISTOR, 300, 200, 300, 300);
    r2->params[0] = 1000.0;
    sim_add_elm(sim, r2);
    sim_add_elm(sim, wire_create(300, 300, 200, 300));

    /* Отдельные ветви для демонстрации форм (подключены к тем же узлам). */
    sim_add_elm(sim, wire_create(300, 200, 400, 200));
    sim_add_elm(sim, elm_create(ELM_CAPACITOR, 400, 200, 400, 300));
    sim_add_elm(sim, wire_create(400, 300, 300, 300));

    sim_add_elm(sim, wire_create(400, 200, 480, 200));
    sim_add_elm(sim, elm_create(ELM_DIODE, 480, 200, 480, 300));
    sim_add_elm(sim, wire_create(480, 300, 400, 300));

    analyze_circuit(sim);
    stamp_circuit(sim);
    run_circuit(sim);
    return sim;
}

ATOM window_register_class(HINSTANCE hInstance, HICON hIcon, HICON hIconSm)
{
    WNDCLASSEXW wc = {0};

    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = MainWndProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = hIcon;
    wc.hIconSm       = hIconSm;
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = WNDCLASS_MAIN;
    wc.lpszMenuName  = MAKEINTRESOURCEW(IDR_MAINMENU);

    return RegisterClassExW(&wc);
}

HWND window_create(HINSTANCE hInstance, int nCmdShow)
{
    HWND hWnd = CreateWindowExW(
        0,
        WNDCLASS_MAIN,
        APP_TITLE,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        DEFAULT_WINDOW_W, DEFAULT_WINDOW_H,
        NULL, NULL, hInstance, NULL);

    if (hWnd == NULL)
        return NULL;

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    return hWnd;
}

/* Отрисовать сцену в заданный HDC с двойной буферизацией. */
static void render_scene(HDC hdc, AppState *st)
{
    /* Буфер в памяти. */
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, st->clientW, st->clientH);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    /* Фон. */
    RECT rc = { 0, 0, st->clientW, st->clientH };
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    /* Отрисовка через абстракцию Gfx. */
    Gfx *g = gfx_gdi_create(memDC);
    g->scale = st->view.scale;
    g->originX = st->view.originX;
    g->originY = st->view.originY;

    /* Видимая область в мировых координатах. */
    int wx0 = (int)((0 - g->originX) / g->scale);
    int wy0 = (int)((0 - g->originY) / g->scale);
    int wx1 = (int)((st->clientW - g->originX) / g->scale);
    int wy1 = (int)((st->clientH - g->originY) / g->scale);

    scene_draw_grid(g, &st->view, wx0, wy0, wx1, wy1);
    scene_draw_circuit(g, st->sim, &st->view);

    gfx_gdi_destroy(g);

    /* Копируем буфер в окно. */
    BitBlt(hdc, 0, 0, st->clientW, st->clientH, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    static AppState *st = NULL;

    switch (msg) {
    case WM_CREATE: {
        st = (AppState *)calloc(1, sizeof(AppState));
        st->sim = create_demo_circuit();
        st->view.scale = 1.0;
        st->view.originX = 0;
        st->view.originY = 0;
        st->view.gridStep = GRID_STEP;
        st->view.showGrid = 1;
        st->view.showValues = 1;
        st->clientW = DEFAULT_WINDOW_W;
        st->clientH = DEFAULT_WINDOW_H;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)st);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        if (st)
            render_scene(hdc, st);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_SIZE: {
        if (st) {
            st->clientW = LOWORD(lParam);
            st->clientH = HIWORD(lParam);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        /* Фон рисуем сами в буфере — избегаем мерцания. */
        return 1;

    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        if (st) {
            sim_destroy(st->sim);
            free(st);
            st = NULL;
        }
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
