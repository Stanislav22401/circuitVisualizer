/*
 * main.c — точка входа приложения CircuitVisualizer.
 *
 * Инициализирует общие элементы управления, регистрирует класс
 * главного окна, создаёт окно и запускает цикл обработки сообщений.
 */
#include "app.h"

/*
 * Загрузка иконки приложения из ресурсов.
 * При отсутствии ресурса возвращает NULL — окно использует иконку по умолчанию.
 */
static HICON load_app_icon(HINSTANCE hInstance, int cx, int cy)
{
    return (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APPICON),
                             IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                    PWSTR pCmdLine, int nCmdShow)
{
    (void)hPrevInstance;
    (void)pCmdLine;

    /* Инициализация общих элементов управления Win32. */
    INITCOMMONCONTROLSEX icc = {0};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_WIN95_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    HICON hIcon   = load_app_icon(hInstance, GetSystemMetrics(SM_CXICON),
                                  GetSystemMetrics(SM_CYICON));
    HICON hIconSm = load_app_icon(hInstance, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON));

    if (!window_register_class(hInstance, hIcon, hIconSm)) {
        MessageBoxW(NULL, L"Не удалось зарегистрировать класс окна.",
                    APP_NAME, MB_ICONERROR | MB_OK);
        return 1;
    }

    HWND hWnd = window_create(hInstance, nCmdShow);
    if (hWnd == NULL) {
        MessageBoxW(NULL, L"Не удалось создать главное окно.",
                    APP_NAME, MB_ICONERROR | MB_OK);
        return 1;
    }

    /* Цикл обработки сообщений с акселераторами. */
    HACCEL hAccel = LoadAcceleratorsW(hInstance,
                                      MAKEINTRESOURCEW(IDR_MAINACCEL));

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (hAccel && TranslateAcceleratorW(hWnd, hAccel, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
