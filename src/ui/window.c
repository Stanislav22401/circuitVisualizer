/*
 * ui/window.c — регистрация класса главного окна, создание окна
 * и обработка оконных сообщений.
 */
#include "app.h"

/* Прототипы обработчиков (реализуются в других модулях ui/) */
static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/*
 * Зарегистрировать класс главного окна.
 * Возвращает ненулевое значение при успехе.
 */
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

/*
 * Создать главное окно приложения.
 */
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

/*
 * Оконная процедура главного окна.
 * На этапе 0 обрабатываются только базовые сообщения:
 * создание, перерисовка (заливка фоном), закрытие, уничтожение.
 */
static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE:
        /* Здесь позднее будут создаваться дочерние элементы UI. */
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        /* На этапе 0 область просто очищается фоном окна. */
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_SIZE:
        /* Заглушка: позднее здесь будет пересчёт буфера отрисовки. */
        return 0;

    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
