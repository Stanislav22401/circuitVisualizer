/*
 * ui/window.c — главное окно и редактор схемы.
 *
 * Этап 6: интерактивное редактирование — выделение, перетаскивание,
 * поворот/отражение, добавление из палитры, удаление, копирование/вставка,
 * отмена/повтор, зум и панорамирование. Вся логика редактирования — в
 * core/editor.c; здесь только трансляция событий Win32 в вызовы редактора.
 */
#include "app.h"

#include <stdlib.h>
#include <string.h>

#include "core/sim.h"
#include "core/gfx.h"
#include "core/editor.h"
#include "core/serialize.h"
#include "core/scope.h"
#include "core/elements/elements.h"
#include "render/gfx_gdi.h"
#include "render/scene.h"
#include "render/icons.h"
#include "io/file.h"
#include "ui/scope.h"

/* Панель инструментов (common control). Высота вычисляется в рантайме. */

/* Идентификаторы команд палитры. */
#define ID_PALETTE_BASE 3000

/* Состояние приложения. */
typedef struct AppState {
    CircuitSim *sim;
    Editor     *ed;
    SceneView   view;
    int         clientW, clientH;

    int  paletteCount;   /* число кнопок палитры (диапазон ID) */

    HWND hToolbar;       /* панель инструментов (ToolbarWindow32) */
    int  toolbarH;       /* высота панели инструментов */
    HIMAGELIST hToolbarIml; /* список изображений кнопок */
    HWND hStatus;        /* строка состояния */

    int  spaceDown;      /* пробел зажат (панорамирование) */
    int  panning;        /* средняя кнопка/пробел + ЛКМ */

    /* Ручка-вывод под курсором (для подсветки при наведении). */
    int  hoverHandleElm;   /* элемент под курсором, чья ручка «хватается» */
    int  hoverHandlePost;  /* 0/1 — какая ручка, -1 — нет */

    /* Симуляция. */
    int  running;        /* идёт ли расчёт */
    int  iterPerFrame;   /* итераций на кадр (скорость) */
    int  showCurrent;    /* цвет по току (иначе по напряжению) */
    int  showDots;       /* анимация тока */
    unsigned long frame; /* счётчик кадров */

    Document doc;        /* текущий документ (путь + флаг изменений) */

    Scope *scope;        /* модель осциллографа */
    HWND   hScope;       /* окно осциллографа */
} AppState;

static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
static void update_status(AppState *st);

/* Типы палитры (порядок кнопок) + иконка компонента. */
static const struct { int type; const wchar_t *label; int icon; } g_palette[] = {
    { ELM_RESISTOR,     L"R",  IDR_ICON_ELM_RESISTOR     },
    { ELM_WIRE,         L"W",  IDR_ICON_ELM_WIRE         },
    { ELM_GROUND,       L"G",  IDR_ICON_ELM_GROUND       },
    { ELM_VOLTAGE_DC,   L"V",  IDR_ICON_ELM_VOLTAGE_DC   },
    { ELM_VOLTAGE_SINE, L"~",  IDR_ICON_ELM_VOLTAGE_SINE },
    { ELM_CAPACITOR,    L"C",  IDR_ICON_ELM_CAPACITOR    },
    { ELM_INDUCTOR,     L"L",  IDR_ICON_ELM_INDUCTOR     },
    { ELM_SWITCH,       L"S",  IDR_ICON_ELM_SWITCH       },
    { ELM_DIODE,        L"D",  IDR_ICON_ELM_DIODE        },
    { ELM_TRANSISTOR,   L"T",  IDR_ICON_ELM_TRANSISTOR   },
};

/* Полные названия компонентов для подсказок. */
static const wchar_t *g_paletteNames[] = {
    L"Резистор", L"Провод", L"Земля", L"Источник DC",
    L"Источник синуса", L"Конденсатор", L"Катушка индуктивности",
    L"Выключатель", L"Диод", L"Транзистор",
};

/* Преобразование экранных координат в мировые. */
static void screen_to_world(AppState *st, int sx, int sy, int *wx, int *wy)
{
    double sc = st->ed->scale > 0.01 ? st->ed->scale : 1.0;
    *wx = (int)((sx - st->ed->originX) / sc);
    *wy = (int)((sy - st->ed->originY) / sc);
}

/* Привязать координату к сетке. */
static int snap(int v, int step)
{
    return ((v + step / 2) / step) * step;
}

/* Инвалидировать только область схемы (между тулбаром и статус-баром),
 * чтобы не перерисовывать кнопки и строку состояния — иначе мерцание. */
static void invalidate_canvas(AppState *st, HWND hWnd)
{
    RECT rc;
    GetClientRect(hWnd, &rc);
    rc.top = st->toolbarH;
    if (st->hStatus) {
        RECT sr;
        GetWindowRect(st->hStatus, &sr);
        rc.bottom -= (sr.bottom - sr.top);
    }
    InvalidateRect(hWnd, &rc, FALSE);
}

/* Пересобрать и пересчитать схему после изменения. */
static void rebuild(AppState *st, HWND hWnd)
{
    analyze_circuit(st->sim);
    stamp_circuit(st->sim);
    run_circuit(st->sim);
    st->view.scale = st->ed->scale;
    st->view.originX = st->ed->originX;
    st->view.originY = st->ed->originY;

    /* Схема изменилась — документ «грязный». */
    st->doc.modified = 1;
    file_update_title(hWnd, &st->doc);
    invalidate_canvas(st, hWnd);
}

/* ------------------------------------------------------------------ */
/* Файловые операции                                                   */
/* ------------------------------------------------------------------ */

/* Сбросить состояние симуляции после загрузки/новой схемы. */
static void reset_simulation(AppState *st)
{
    for (int i = 0; i < st->sim->elmCount; i++)
        if (st->sim->elms[i]->reset)
            st->sim->elms[i]->reset(st->sim->elms[i]);
    st->sim->t = 0;
    analyze_circuit(st->sim);
    stamp_circuit(st->sim);
    run_circuit(st->sim);
}

/* Спросить пользователя о сохранении изменений.
 * Возвращает 0 — отмена (не продолжать), 1 — можно продолжать. */
static int confirm_save(AppState *st, HWND hWnd)
{
    if (!st->doc.modified)
        return 1;

    int rc = MessageBoxW(hWnd,
        L"Схема изменена. Сохранить изменения?",
        L"CircuitVisualizer", MB_YESNOCANCEL | MB_ICONQUESTION);

    if (rc == IDCANCEL)
        return 0;
    if (rc == IDNO)
        return 1;

    /* Сохранить. */
    if (!st->doc.path[0]) {
        if (!file_save_dialog(hWnd, &st->doc))
            return 0;   /* отменён диалог */
    }
    file_save(st->sim, &st->doc);
    file_update_title(hWnd, &st->doc);
    return 1;
}

/* Действие «Файл → Новый». */
static void do_new(AppState *st, HWND hWnd)
{
    if (!confirm_save(st, hWnd))
        return;
    editor_push_undo(st->ed);
    sim_clear(st->sim);
    editor_clear_selection(st->ed);
    st->doc.path[0] = L'\0';
    st->doc.modified = 0;
    reset_simulation(st);
    file_update_title(hWnd, &st->doc);
    invalidate_canvas(st, hWnd);
}

/* Действие «Файл → Открыть». */
static void do_open(AppState *st, HWND hWnd)
{
    if (!confirm_save(st, hWnd))
        return;
    Document d = {0};
    wcsncpy(d.path, st->doc.path, MAX_PATH - 1);
    if (!file_open_dialog(hWnd, &d))
        return;

    if (file_load(st->sim, &d) != 0) {
        MessageBoxW(hWnd, L"Не удалось загрузить файл.",
                    L"Ошибка", MB_ICONERROR | MB_OK);
        return;
    }
    editor_clear_selection(st->ed);
    st->doc = d;
    st->doc.modified = 0;
    reset_simulation(st);
    file_update_title(hWnd, &st->doc);
    update_status(st);
    invalidate_canvas(st, hWnd);
}

/* Действие «Файл → Сохранить» (при отсутствии пути — «Сохранить как»). */
static void do_save(AppState *st, HWND hWnd, int saveAs)
{
    if (saveAs || !st->doc.path[0]) {
        if (!file_save_dialog(hWnd, &st->doc))
            return;
    }
    if (file_save(st->sim, &st->doc) != 0) {
        MessageBoxW(hWnd, L"Не удалось сохранить файл.",
                    L"Ошибка", MB_ICONERROR | MB_OK);
        return;
    }
    file_update_title(hWnd, &st->doc);
}

/* ------------------------------------------------------------------ */
/* Панель инструментов (common control ToolbarWindow32)                */
/* ------------------------------------------------------------------ */

/* Смещение ID кнопок команд в панели (чтобы не конфликтовать с
 * палитрой и с командами меню). */
#define IDTB_BASE 100

/* Размер иконок кнопок toolbar. */
#define TOOLBAR_ICON_SIZE 24

/* Отступ под кнопками (совпадает с естественной высотой панели в одну
 * строку: кнопки 30px, окно 34px). */
#define TOOLBAR_BOTTOM_MARGIN 4

/* Захват вывода-ручки: радиус в мировых пикселях и минимальная длина
 * элемента, у которого выводы «хватаются» (аналоги POSTGRABSQ и
 * MINPOSTGRABSIZE в circuitjs1). */
#define POST_GRAB_SQ    64
#define POST_MIN_SIZE   256

static void toolbar_relayout(AppState *st);

static void create_toolbar(HWND hWnd, HINSTANCE hInst, AppState *st)
{
    /* Команды работы с программой (icon = ID ресурса иконки,
     * 0 у разделителя). */
    static const struct { int cmd; const wchar_t *label; int icon; } cmds[] = {
        { IDM_FILE_NEW,      L"Новый",       IDR_ICON_DOC_NEW },
        { IDM_FILE_OPEN,     L"Открыть",     IDR_ICON_FOLDER },
        { IDM_FILE_SAVE,     L"Сохранить",   IDR_ICON_FLOPPY },
        { 0, NULL, 0 },                       /* разделитель */
        { IDM_EDIT_UNDO,     L"Отменить",    IDR_ICON_CCW },
        { IDM_EDIT_REDO,     L"Повторить",   IDR_ICON_CW },
        { IDM_EDIT_COPY,     L"Копировать",  IDR_ICON_COPY },
        { IDM_EDIT_PASTE,    L"Вставить",    IDR_ICON_PASTE },
        { 0, NULL, 0 },
        { IDM_SIM_RUN,       L"Запуск/Стоп", IDR_ICON_PLAY },
        { IDM_SIM_RESET,     L"Сброс",       IDR_ICON_BACK_IN_TIME },
        { 0, NULL, 0 },
        { IDM_VIEW_ZOOMIN,   L"Приблизить",  IDR_ICON_ZOOM_IN },
        { IDM_VIEW_ZOOMOUT,  L"Отдалить",    IDR_ICON_ZOOM_OUT },
        { IDM_VIEW_GRID,     L"Сетка",       IDR_ICON_LINES },
        { IDM_VIEW_VALUES,   L"Значения",    IDR_ICON_SEARCH },
        { IDM_VIEW_CURRENTS, L"Токи",        IDR_ICON_MAGIC },
        { 0, NULL, 0 },
        { IDM_VIEW_SCOPE,    L"Осциллограф", IDR_ICON_TARGET },
    };

    st->hToolbar = CreateWindowExW(
        0, TOOLBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | TBSTYLE_FLAT | TBSTYLE_LIST |
        TBSTYLE_WRAPABLE | TBSTYLE_TOOLTIPS | CCS_NODIVIDER |
        CCS_NORESIZE,
        0, 0, 0, 0, hWnd, (HMENU)IDC_TOOLBAR, hInst, NULL);
    if (!st->hToolbar)
        return;

    SendMessageW(st->hToolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageW(st->hToolbar, TB_SETBITMAPSIZE, 0,
                 MAKELONG(TOOLBAR_ICON_SIZE, TOOLBAR_ICON_SIZE));

    /* Собираем список изображений: сначала иконки палитры, затем команды. */
    int np = (int)(sizeof(g_palette) / sizeof(g_palette[0]));
    st->paletteCount = np;
    int nc = (int)(sizeof(cmds) / sizeof(cmds[0]));

    int *iconIds = (int *)calloc((size_t)(np + nc), sizeof(int));
    int iconCount = 0;
    /* Индекс изображения для каждой палитры/команды. */
    int *paletteImg = (int *)calloc((size_t)np, sizeof(int));
    int *cmdImg = (int *)calloc((size_t)nc, sizeof(int));

    for (int i = 0; i < np; i++) {
        iconIds[iconCount] = g_palette[i].icon;
        paletteImg[i] = iconCount++;
    }
    for (int i = 0; i < nc; i++) {
        if (cmds[i].icon) {
            iconIds[iconCount] = cmds[i].icon;
            cmdImg[i] = iconCount++;
        } else {
            cmdImg[i] = -1;
        }
    }

    st->hToolbarIml = icons_create_imagelist(hInst, iconIds, iconCount,
                                             TOOLBAR_ICON_SIZE);
    free(iconIds);
    if (st->hToolbarIml)
        SendMessageW(st->hToolbar, TB_SETIMAGELIST, 0,
                     (LPARAM)st->hToolbarIml);

    int total = np + 1 /* разделитель */ + nc;
    TBBUTTON *btns = (TBBUTTON *)calloc((size_t)total, sizeof(TBBUTTON));
    int n = 0;

    for (int i = 0; i < np; i++) {
        btns[n].iBitmap = paletteImg[i];
        btns[n].idCommand = ID_PALETTE_BASE + i;
        btns[n].fsState = TBSTATE_ENABLED;
        btns[n].fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE;   /* только иконка */
        btns[n].iString = 0;             /* текст даём через подсказку */
        n++;
    }

    /* Разделитель между палитрой и командами. */
    btns[n].fsStyle = BTNS_SEP;
    n++;

    for (int i = 0; i < nc; i++) {
        if (cmds[i].label == NULL) {
            btns[n].fsStyle = BTNS_SEP;
            n++;
            continue;
        }
        btns[n].iBitmap = cmdImg[i];
        btns[n].idCommand = cmds[i].cmd;
        btns[n].fsState = TBSTATE_ENABLED;
        btns[n].fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
        btns[n].iString = (INT_PTR)cmds[i].label;
        n++;
    }

    SendMessageW(st->hToolbar, TB_ADDBUTTONSW, (WPARAM)n, (LPARAM)btns);
    free(btns);
    free(paletteImg);
    free(cmdImg);

    /* Раскладываем по ширине окна и запоминаем высоту. */
    toolbar_relayout(st);
}

/* Зафиксировать натуральную ширину каждой кнопки toolbar.
 *
 * Wine-реализация TOOLBAR_WrapToolbar при переносе строк берёт для всех
 * кнопок с BTNS_AUTOSIZE ширину САМОЙ ШИРОКОЙ кнопки (infoPtr->nButtonWidth),
 * а не ширину конкретной кнопки. Из-за этого суммарная ширина строки
 * завышается, и перенос происходит раньше времени — при широком окне
 * остаётся пустое место справа. Явно задавая TBIF_SIZE каждой кнопке,
 * заставляем контрол использовать корректные ширины.
 *
 * На «настоящем» Windows это лишь фиксирует уже вычисленную ширину,
 * поэтому поведение не меняется. */
static void toolbar_pin_button_widths(HWND tb)
{
    int n = (int)SendMessageW(tb, TB_BUTTONCOUNT, 0, 0);
    for (int i = 0; i < n; i++) {
        TBBUTTONINFOW bi = {0};
        bi.cbSize = sizeof(bi);
        bi.dwMask = TBIF_BYINDEX | TBIF_STYLE;
        if (SendMessageW(tb, TB_GETBUTTONINFO, (WPARAM)i, (LPARAM)&bi) <= 0)
            continue;
        if (bi.fsStyle & BTNS_SEP)
            continue;                 /* разделитель ширину не задаём */
        RECT ir;
        if (!SendMessageW(tb, TB_GETITEMRECT, i, (LPARAM)&ir))
            continue;
        TBBUTTONINFOW set = {0};
        set.cbSize = sizeof(set);
        set.dwMask = TBIF_BYINDEX | TBIF_SIZE;
        set.cx = (WORD)(ir.right - ir.left);
        SendMessageW(tb, TB_SETBUTTONINFO, (WPARAM)i, (LPARAM)&set);
    }
}

/* Пересчитать раскладку и высоту toolbar под текущую ширину окна.
 *
 * Используем CCS_NORESIZE: тогда TB_AUTOSIZE пересчитывает раскладку, но
 * не трогает размер окна — размером управляем мы. Это нужно, потому что
 * Wine-функция TOOLBAR_LayoutToolbar при переносе строки, попавшем на
 * разделитель (BTNS_SEP), увеличивает счётчик строк дважды — и nRows, и
 * nSepRows (dlls/comctl32/toolbar.c). infoPtr->nRows оказывается на 1
 * больше реального, и окно toolbar получило бы высоту лишней строки —
 * под кнопками оставалась бы пустая полоса. Поэтому высоту задаём по
 * фактическому низу кнопок. */
static void toolbar_relayout(AppState *st)
{
    if (!st->hToolbar)
        return;
    HWND tb = st->hToolbar;

    RECT pr;
    GetClientRect(GetParent(tb), &pr);
    int width = pr.right;

    RECT wr;
    GetWindowRect(tb, &wr);
    SetWindowPos(tb, NULL, 0, 0, width, wr.bottom - wr.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    /* Раскладка под новую ширину; фиксируем ширины кнопок и повторяем. */
    SendMessageW(tb, TB_AUTOSIZE, 0, 0);
    toolbar_pin_button_widths(tb);
    SendMessageW(tb, TB_AUTOSIZE, 0, 0);

    /* Высота по фактическому низу кнопок. */
    int n = (int)SendMessageW(tb, TB_BUTTONCOUNT, 0, 0);
    int bottom = 0;
    for (int i = 0; i < n; i++) {
        RECT ir;
        if (SendMessageW(tb, TB_GETITEMRECT, i, (LPARAM)&ir))
            if (ir.bottom > bottom)
                bottom = ir.bottom;
    }
    if (bottom <= 0)
        bottom = TOOLBAR_ICON_SIZE;
    int h = bottom + TOOLBAR_BOTTOM_MARGIN;
    SetWindowPos(tb, NULL, 0, 0, width, h,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    st->toolbarH = h;
}

/* Строка состояния. */
static void create_status(HWND hWnd, HINSTANCE hInst, AppState *st)
{
    (void)hInst;
    st->hStatus = CreateStatusWindowW(
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        L"Готово", hWnd, IDC_STATUS);
}

/* Обновить текст строки состояния. */
static void update_status(AppState *st)
{
    if (!st || !st->hStatus)
        return;
    wchar_t buf[160];
    const wchar_t *mode = L"выделение";
    wchar_t modeBuf[64] = L"выделение";
    if (st->ed->pendingType) {
        for (int i = 0; i < st->paletteCount; i++) {
            if (g_palette[i].type == st->ed->pendingType) {
                swprintf(modeBuf, 64, L"добавление: %ls", g_paletteNames[i]);
                break;
            }
        }
        mode = modeBuf;
    }
    swprintf(buf, 160, L"%ls | %ls | шагов/кадр: %d | t = %.6g с | элементов: %d",
             st->running ? L"работает" : L"остановлено",
             mode, st->iterPerFrame, st->sim->t, st->sim->elmCount);
    SendMessageW(st->hStatus, SB_SETTEXTW, 0, (LPARAM)buf);
}

/* Подсветить кнопку палитры, соответствующую активному режиму добавления
 * (или снять подсветку, если режим выключен). */
static void palette_highlight(AppState *st)
{
    if (!st || !st->hToolbar)
        return;
    for (int i = 0; i < st->paletteCount; i++) {
        int pressed = (st->ed->pendingType == g_palette[i].type) ? TBSTATE_PRESSED : 0;
        SendMessageW(st->hToolbar, TB_SETSTATE,
                     (WPARAM)(ID_PALETTE_BASE + i),
                     (LPARAM)(TBSTATE_ENABLED | pressed));
    }
}

/* Включить режим добавления элемента и обновить подсказки интерфейса. */
static void start_add(AppState *st, HWND hWnd, int type)
{
    editor_begin_add(st->ed, type);
    palette_highlight(st);
    SetCursor(LoadCursorW(NULL, IDC_CROSS));
    update_status(st);
    invalidate_canvas(st, hWnd);
}

/* Вернуться в режим выделения. */
static void cancel_add(AppState *st, HWND hWnd)
{
    editor_cancel_add(st->ed);
    palette_highlight(st);
    update_status(st);
    invalidate_canvas(st, hWnd);
}

/* Контекстное меню по правому клику на элементе (аналог elmMenuBar в
 * circuitjs1). hMenu — подменю «Правка», по клику на элементе — его
 * действия. */
static void show_context_menu(AppState *st, HWND hWnd, int x, int y)
{
    int wx, wy;
    screen_to_world(st, x, y, &wx, &wy);
    int idx = sim_find_elm_at(st->sim, wx, wy);

    HMENU hMenu = CreatePopupMenu();
    if (!hMenu)
        return;

    if (idx >= 0) {
        CircuitElm *e = st->sim->elms[idx];
        if (!editor_is_selected(st->ed, idx))
            editor_select(st->ed, idx, 0);
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_PROPERTIES, L"Свойства...");
        if (elm_param_count(e) == 0)
            EnableMenuItem(hMenu, IDM_EDIT_PROPERTIES, MF_BYCOMMAND | MF_GRAYED);
        AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_ROTATE, L"Повернуть\tR");
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_FLIP, L"Отразить\tF");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_CUT, L"Вырезать\tCtrl+X");
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_COPY, L"Копировать\tCtrl+C");
        AppendMenuW(hMenu, MF_STRING, IDM_EDIT_DELETE, L"Удалить\tDel");
    } else {
        /* Клик по пустому месту — меню добавления элементов. */
        AppendMenuW(hMenu, MF_STRING, IDM_DRAW_SELECT, L"Режим выделения");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
        for (int i = 0; i < st->paletteCount; i++) {
            UINT flags = MF_STRING;
            if (st->ed->pendingType == g_palette[i].type)
                flags |= MF_CHECKED;
            AppendMenuW(hMenu, flags, IDM_DRAW_BASE + i, g_paletteNames[i]);
        }
    }

    POINT pt = { x, y };
    ClientToScreen(hWnd, &pt);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_LEFTALIGN,
                   pt.x, pt.y, 0, hWnd, NULL);
    DestroyMenu(hMenu);
}

/* ------------------------------------------------------------------ */
/* Отрисовка                                                           */
/* ------------------------------------------------------------------ */

static void render_scene(HDC hdc, AppState *st)
{
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, st->clientW, st->clientH);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    RECT rc = { 0, 0, st->clientW, st->clientH };
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    Gfx *g = gfx_gdi_create(memDC);
    double scale = st->view.scale > 0.01 ? st->view.scale : 1.0;
    g->scale = scale;
    g->originX = st->view.originX;
    g->originY = st->view.originY;
    g->showDots = st->showDots && st->running;
    g->colorByCurrent = st->showCurrent;

    int wx0 = (int)((0 - g->originX) / scale);
    int wy0 = (int)((st->toolbarH - g->originY) / scale);
    int wx1 = (int)((st->clientW - g->originX) / scale);
    int wy1 = (int)((st->clientH - g->originY) / scale);

    scene_draw_grid(g, &st->view, wx0, wy0, wx1, wy1);
    scene_draw_circuit(g, st->sim, &st->view);

    /* Рамки выделения. */
    for (int i = 0; i < st->ed->selCount; i++) {
        CircuitElm *e = st->sim->elms[st->ed->selection[i]];
        g->setColor(g, GFX_SELECT);
        g->setLineWidth(g, 2.0);
        g->drawRect(g, e->bbox[0], e->bbox[1],
                    e->bbox[2] - e->bbox[0], e->bbox[3] - e->bbox[1]);
    }

    /* Ручки-выводы выделенных элементов (для изменения размера). Квадрат
     * чуть больше у ручки под курсором (как drawHandles в circuitjs1).
     * Ручки — в точках (x,y) и (x2,y2), как в эталоне. */
    for (int i = 0; i < st->ed->selCount; i++) {
        int ei = st->ed->selection[i];
        CircuitElm *e = st->sim->elms[ei];
        int two = (e->getPostCount ? e->getPostCount(e) : 2) > 1;
        int hx[2] = { e->x, e->x2 };
        int hy[2] = { e->y, e->y2 };
        for (int p = 0; p < (two ? 2 : 1); p++) {
            int hl = (st->hoverHandleElm == ei && st->hoverHandlePost == p);
            int r = hl ? 5 : 3;
            g->setColor(g, GFX_SELECT);
            g->fillRect(g, hx[p] - r, hy[p] - r, 2 * r, 2 * r);
        }
    }
    /* Ручки элемента под курсором, если он не выделен — чтобы было видно,
     * что за вывод можно потянуть. */
    if (st->hoverHandleElm >= 0 &&
        !editor_is_selected(st->ed, st->hoverHandleElm)) {
        CircuitElm *e = st->sim->elms[st->hoverHandleElm];
        int two = (e->getPostCount ? e->getPostCount(e) : 2) > 1;
        int hx[2] = { e->x, e->x2 };
        int hy[2] = { e->y, e->y2 };
        for (int p = 0; p < (two ? 2 : 1); p++) {
            int r = (st->hoverHandlePost == p) ? 5 : 3;
            g->setColor(g, GFX_SELECT);
            g->fillRect(g, hx[p] - r, hy[p] - r, 2 * r, 2 * r);
        }
    }

    /* «Призрак» добавляемого элемента. */
    CircuitElm *ghost = editor_make_ghost(st->ed);
    if (ghost) {
        ghost->selected = 0;
        scene_draw_elm(g, ghost, &st->view);
        elm_destroy(ghost);
    }

    /* Рамка выделения (rubber-band). */
    if (st->ed->selecting) {
        int x1 = st->ed->selRectX0 < st->ed->selRectX1 ? st->ed->selRectX0 : st->ed->selRectX1;
        int x2 = st->ed->selRectX0 > st->ed->selRectX1 ? st->ed->selRectX0 : st->ed->selRectX1;
        int y1 = st->ed->selRectY0 < st->ed->selRectY1 ? st->ed->selRectY0 : st->ed->selRectY1;
        int y2 = st->ed->selRectY0 > st->ed->selRectY1 ? st->ed->selRectY0 : st->ed->selRectY1;
        g->setColor(g, GFX_SELECT);
        g->setLineWidth(g, 1.0);
        g->drawRect(g, x1, y1, x2 - x1, y2 - y1);
    }

    gfx_gdi_destroy(g);

    BitBlt(hdc, 0, 0, st->clientW, st->clientH, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

/* ------------------------------------------------------------------ */
/* Оконная процедура                                                   */
/* ------------------------------------------------------------------ */

static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    AppState *st = (AppState *)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    switch (msg) {
    case WM_CREATE: {
        st = (AppState *)calloc(1, sizeof(AppState));
        st->sim = sim_create();
        st->sim->adjustTimeStep = 1;
        st->ed = editor_create(st->sim);
        st->view.scale = st->ed->scale;   /* 1.0 — иначе деление на 0 при отрисовке */
        st->view.originX = st->ed->originX;
        st->view.originY = st->ed->originY;
        st->view.gridStep = GRID_STEP;
        st->view.showGrid = 1;
        st->view.showValues = 1;
        st->clientW = DEFAULT_WINDOW_W;
        st->clientH = DEFAULT_WINDOW_H;
        st->running = 1;          /* симуляция запущена по умолчанию */
        st->iterPerFrame = 1;
        st->showDots = 1;
        st->showCurrent = 0;
        st->hoverHandleElm = -1;
        st->hoverHandlePost = -1;
        st->scope = scope_create();
        scope_attach_sim(st->scope, st->sim);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)st);

        HINSTANCE hInst = ((LPCREATESTRUCTW)lParam)->hInstance;
        icons_init();
        create_toolbar(hWnd, hInst, st);
        create_status(hWnd, hInst, st);
        scope_window_register(hInst);
        SetTimer(hWnd, TIMER_SIMULATION, TIMER_SIM_MS, NULL);   /* ~60 FPS */
        file_update_title(hWnd, &st->doc);
        update_status(st);
        return 0;
    }

    /* Кадр симуляции: несколько шагов расчёта + обновление анимации. */
    case WM_TIMER:
        if (st && st->running) {
            for (int i = 0; i < st->iterPerFrame; i++) {
                run_circuit(st->sim);
                scope_sample(st->scope);
            }
            /* Обновляем фазу точек тока у всех элементов. */
            for (int i = 0; i < st->sim->elmCount; i++)
                elm_update_dot_count(st->sim->elms[i], st->running);
            st->frame++;
            if ((st->frame % 15) == 0)
                update_status(st);
            scope_window_refresh(st->hScope);
            invalidate_canvas(st, hWnd);
        }
        return 0;

    /* Галочки в меню перед показом. */
    case WM_INITMENUPOPUP: {
        HMENU hMenu = (HMENU)wParam;
        if (!st)
            return 0;
        CheckMenuItem(hMenu, IDM_VIEW_GRID,
                      MF_BYCOMMAND | (st->view.showGrid ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(hMenu, IDM_VIEW_VALUES,
                      MF_BYCOMMAND | (st->view.showValues ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(hMenu, IDM_VIEW_CURRENTS,
                      MF_BYCOMMAND | (st->showCurrent ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(hMenu, IDM_SIM_RUN,
                      MF_BYCOMMAND | (st->running ? MF_CHECKED : MF_UNCHECKED));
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

    case WM_SIZE:
        if (st) {
            st->clientW = LOWORD(lParam);
            st->clientH = HIWORD(lParam);
            toolbar_relayout(st);
            if (st->hStatus)
                SendMessageW(st->hStatus, WM_SIZE, 0, 0);
        }
        return 0;

    case WM_ERASEBKGND: {
        /* Стираем фон кистью класса. Возвращать 1 нельзя: toolbar с
         * TBSTYLE_FLAT берёт фон у родителя, и без стирания подсветка
         * кнопки при уходе мыши остаётся («залипает»). Мерцание при этом
         * не возникает — двойная буферизация в render_scene всё равно
         * закрашивает всю область схемы. */
        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        return 1;
    }

    /* ---------------- Мышь ---------------- */

    case WM_LBUTTONDOWN:
        if (!st)
            break;
        SetFocus(hWnd);
        {
            int wx, wy;
            int rawx, rawy;
            screen_to_world(st, LOWORD(lParam), HIWORD(lParam), &wx, &wy);
            rawx = wx; rawy = wy;
            wx = snap(wx, GRID_STEP);
            wy = snap(wy, GRID_STEP);

            if (st->ed->pendingType) {
                /* Добавление: первый клик — начало, второй — фиксация.
                 * Режим остаётся активным (залипающий) для серии элементов. */
                if (editor_add_click(st->ed, wx, wy)) {
                    rebuild(st, hWnd);
                    update_status(st);
                } else {
                    invalidate_canvas(st, hWnd);
                }
                break;
            }

            int idx = sim_find_elm_at(st->sim, rawx, rawy);
            int ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

            /* Захват вывода-ручки: если клик рядом с концом элемента,
             * начинаем тянуть именно этот конец (изменение размера), а не
             * перемещать элемент целиком (как MODE_DRAG_POST в circuitjs1). */
            int postElm = -1, postNum = -1;
            for (int i = st->sim->elmCount - 1; i >= 0; i--) {
                int p = elm_handle_grabbed(st->sim->elms[i], rawx, rawy,
                                           POST_GRAB_SQ, POST_MIN_SIZE);
                if (p >= 0) {
                    postElm = i;
                    postNum = p;
                    break;
                }
            }
            if (postElm >= 0) {
                CircuitElm *pe = st->sim->elms[postElm];
                int gx = (postNum == 0) ? pe->x : pe->x2;
                int gy = (postNum == 0) ? pe->y : pe->y2;
                editor_select(st->ed, postElm, 0);
                editor_push_undo(st->ed);
                editor_begin_drag_post(st->ed, postElm, postNum, gx, gy);
                st->ed->dragLastX = wx;
                st->ed->dragLastY = wy;
                invalidate_canvas(st, hWnd);
                break;
            }

            if (idx >= 0) {
                /* Выключатель переключается кликом по центральной зоне
                 * (как doSwitch/getSwitchRect в circuitjs1). Клик по усам
                 * вне этой зоны — обычное выделение и перемещение. */
                CircuitElm *e = st->sim->elms[idx];
                if (e->type == ELM_SWITCH &&
                    elm_switch_in_toggle_zone(e, rawx, rawy)) {
                    editor_push_undo(st->ed);
                    elm_switch_toggle(e);
                    rebuild(st, hWnd);
                    break;
                }
                if (!editor_is_selected(st->ed, idx))
                    editor_select(st->ed, idx, ctrl);
                st->ed->dragging = 1;
                st->ed->dragStartX = wx;
                st->ed->dragStartY = wy;
                st->ed->dragLastX = wx;
                st->ed->dragLastY = wy;
                editor_push_undo(st->ed);
            } else {
                /* Пустое место: начинаем выделение рамкой (как selectArea
                 * в circuitjs1). Ctrl добавляет к текущему выделению. */
                editor_begin_select(st->ed, rawx, rawy, ctrl);
            }
            invalidate_canvas(st, hWnd);
        }
        return 0;

    case WM_LBUTTONDBLCLK:
        if (!st)
            break;
        {
            int wx, wy;
            screen_to_world(st, LOWORD(lParam), HIWORD(lParam), &wx, &wy);
            int idx = sim_find_elm_at(st->sim, wx, wy);
            if (idx >= 0) {
                CircuitElm *e = st->sim->elms[idx];
                int pc = elm_param_count(e);
                if (pc > 0) {
                    editor_push_undo(st->ed);
                    for (int i = 0; i < pc; i++)
                        dialog_edit_param(hWnd, e, i);
                    rebuild(st, hWnd);
                }
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (st) {
            if (st->ed->selecting)
                editor_end_select(st->ed);
            if (st->ed->dragPost >= 0)
                editor_end_drag_post(st->ed);
            st->ed->dragging = 0;
            st->panning = 0;
            invalidate_canvas(st, hWnd);
        }
        return 0;

    case WM_RBUTTONUP:
        if (!st)
            break;
        /* Контекстное меню: на элементе — его действия, на пустом месте —
         * список элементов для добавления. */
        show_context_menu(st, hWnd, LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_SETCURSOR:
        /* В режиме добавления — перекрестие, иначе обычная стрелка. */
        if (st && LOWORD(lParam) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL,
                        st->ed->pendingType ? IDC_CROSS : IDC_ARROW));
            return 1;
        }
        break;

    case WM_MOUSEMOVE:
        if (!st)
            break;
        {
            int wx, wy;
            screen_to_world(st, LOWORD(lParam), HIWORD(lParam), &wx, &wy);

            /* Протягивание нового элемента: обновляем вторую точку. */
            if (st->ed->adding) {
                editor_add_move(st->ed,
                                snap(wx, GRID_STEP), snap(wy, GRID_STEP));
                invalidate_canvas(st, hWnd);
                break;
            }

            /* Выделение рамкой. */
            if (st->ed->selecting) {
                editor_select_move(st->ed, wx, wy);
                invalidate_canvas(st, hWnd);
                break;
            }

            /* Перетаскивание вывода-ручки (с привязкой к сетке). */
            if (st->ed->dragPost >= 0) {
                editor_drag_post_to(st->ed,
                                    snap(wx, GRID_STEP), snap(wy, GRID_STEP));
                rebuild(st, hWnd);
                break;
            }

            if (st->panning || (st->spaceDown && (wParam & MK_LBUTTON))) {
                /* Панорамирование. */
                st->ed->originX += (wx - st->ed->dragLastX) *
                                   (int)st->ed->scale;
                st->ed->originY += (wy - st->ed->dragLastY) *
                                   (int)st->ed->scale;
                st->ed->dragLastX = wx;
                st->ed->dragLastY = wy;
                rebuild(st, hWnd);
                break;
            }

            if (st->ed->dragging) {
                int sx = snap(wx, GRID_STEP);
                int sy = snap(wy, GRID_STEP);
                int dx = sx - st->ed->dragLastX;
                int dy = sy - st->ed->dragLastY;
                if (dx || dy) {
                    editor_move_selection(st->ed, dx, dy);
                    st->ed->dragLastX = sx;
                    st->ed->dragLastY = sy;
                    rebuild(st, hWnd);
                }
                break;
            }

            /* Подсветка ручки-вывода под курсором. */
            {
                int he = -1, hp = -1;
                for (int i = st->sim->elmCount - 1; i >= 0; i--) {
                    int p = elm_handle_grabbed(st->sim->elms[i], wx, wy,
                                               POST_GRAB_SQ, POST_MIN_SIZE);
                    if (p >= 0) { he = i; hp = p; break; }
                }
                if (he != st->hoverHandleElm || hp != st->hoverHandlePost) {
                    st->hoverHandleElm = he;
                    st->hoverHandlePost = hp;
                    invalidate_canvas(st, hWnd);
                }
            }
        }
        return 0;

    case WM_MBUTTONDOWN:
        if (st) {
            int wx, wy;
            screen_to_world(st, LOWORD(lParam), HIWORD(lParam), &wx, &wy);
            st->panning = 1;
            st->ed->dragLastX = wx;
            st->ed->dragLastY = wy;
        }
        return 0;

    case WM_MBUTTONUP:
        if (st)
            st->panning = 0;
        return 0;

    case WM_MOUSEWHEEL:
        if (st) {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            POINT p = { LOWORD(lParam), HIWORD(lParam) };
            ScreenToClient(hWnd, &p);
            double factor = (delta > 0) ? 1.1 : (1.0 / 1.1);
            editor_zoom(st->ed, factor, p.x, p.y);
            st->view.scale = st->ed->scale;
            st->view.originX = st->ed->originX;
            st->view.originY = st->ed->originY;
            invalidate_canvas(st, hWnd);
        }
        return 0;

    /* ---------------- Клавиатура ---------------- */

    case WM_KEYDOWN:
        if (!st)
            break;
        switch (wParam) {
        case VK_DELETE:
        case VK_BACK:
            editor_delete_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case VK_SPACE:
            st->spaceDown = 1;
            break;
        case 'R':
            editor_push_undo(st->ed);
            editor_rotate_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case 'F':
            editor_push_undo(st->ed);
            editor_flip_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case 'H':
            st->view.showValues = !st->view.showValues;
            invalidate_canvas(st, hWnd);
            break;
        case VK_ESCAPE:
            editor_cancel_add(st->ed);
            editor_clear_selection(st->ed);
            invalidate_canvas(st, hWnd);
            break;
        default:
            /* Ctrl+Z / Ctrl+Y / Ctrl+C / Ctrl+V / Ctrl+A. */
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                switch (wParam) {
                case 'Z': editor_undo(st->ed); rebuild(st, hWnd); break;
                case 'Y': editor_redo(st->ed); rebuild(st, hWnd); break;
                case 'C': editor_copy(st->ed); break;
                case 'V': {
                    POINT p;
                    GetCursorPos(&p);
                    ScreenToClient(hWnd, &p);
                    int wx, wy;
                    screen_to_world(st, p.x, p.y, &wx, &wy);
                    editor_paste(st->ed, snap(wx, GRID_STEP), snap(wy, GRID_STEP));
                    rebuild(st, hWnd);
                    break;
                }
                case 'A': editor_select_all(st->ed);
                          invalidate_canvas(st, hWnd); break;
                }
            }
            break;
        }
        return 0;

    case WM_KEYUP:
        if (st && wParam == VK_SPACE)
            st->spaceDown = 0;
        return 0;

    /* Подсказки для кнопок палитры (у них нет текста). */
    case WM_NOTIFY: {
        NMHDR *hdr = (NMHDR *)lParam;
        if (st && hdr->code == TBN_GETINFOTIPW) {
            NMTBGETINFOTIPW *tip = (NMTBGETINFOTIPW *)lParam;
            int id = tip->iItem;
            if (id >= ID_PALETTE_BASE &&
                id < ID_PALETTE_BASE + st->paletteCount) {
                const wchar_t *name =
                    g_paletteNames[id - ID_PALETTE_BASE];
                wcsncpy(tip->pszText, name, (size_t)(tip->cchTextMax - 1));
                tip->pszText[tip->cchTextMax - 1] = L'\0';
            }
        }
        return 0;
    }

    /* ---------------- Палитра ---------------- */

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (!st)
            return 0;

        /* Палитра компонентов. */
        if (id >= ID_PALETTE_BASE && id < ID_PALETTE_BASE + st->paletteCount) {
            int idx = id - ID_PALETTE_BASE;
            start_add(st, hWnd, g_palette[idx].type);
            return 0;
        }

        /* Меню «Рисовать»: элементы палитры. */
        if (id >= IDM_DRAW_BASE && id < IDM_DRAW_BASE + st->paletteCount) {
            int idx = id - IDM_DRAW_BASE;
            start_add(st, hWnd, g_palette[idx].type);
            return 0;
        }
        if (id == IDM_DRAW_SELECT) {
            cancel_add(st, hWnd);
            return 0;
        }

        /* Меню «Симуляция». */
        switch (id) {
        case IDM_SIM_RUN:
            st->running = !st->running;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_SIM_RESET:
            /* Esc: выйти из режима добавления и сбросить схему. */
            if (st->ed->pendingType) {
                editor_cancel_add(st->ed);
                palette_highlight(st);
            }
            editor_cancel_select(st->ed);
            for (int i = 0; i < st->sim->elmCount; i++)
                if (st->sim->elms[i]->reset)
                    st->sim->elms[i]->reset(st->sim->elms[i]);
            st->sim->t = 0;
            scope_clear(st->scope);
            analyze_circuit(st->sim);
            stamp_circuit(st->sim);
            invalidate_canvas(st, hWnd);
            break;
        case IDM_SIM_STEP:
            run_circuit(st->sim);
            invalidate_canvas(st, hWnd);
            break;
        case IDM_SIM_SPEED: {
            /* Диалог скорости: шагов на кадр. Реальному времени
             * соответствует iter ≈ (интервал кадров) / (шаг времени). */
            int v = dialog_speed(hWnd, st->iterPerFrame,
                                 TIMER_SIM_MS / 1000.0, st->sim->timeStep);
            if (v >= 1) {
                st->iterPerFrame = v;
                update_status(st);
            }
            break;
        }

        /* Меню «Вид». */
        case IDM_VIEW_GRID:
            st->view.showGrid = !st->view.showGrid;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_VIEW_VALUES:
            st->view.showValues = !st->view.showValues;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_VIEW_CURRENTS:
            st->showCurrent = !st->showCurrent;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_VIEW_ZOOMIN:
            editor_zoom(st->ed, 1.25, st->clientW / 2, st->clientH / 2);
            st->view.scale = st->ed->scale;
            st->view.originX = st->ed->originX;
            st->view.originY = st->ed->originY;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_VIEW_ZOOMOUT:
            editor_zoom(st->ed, 0.8, st->clientW / 2, st->clientH / 2);
            st->view.scale = st->ed->scale;
            st->view.originX = st->ed->originX;
            st->view.originY = st->ed->originY;
            invalidate_canvas(st, hWnd);
            break;
        case IDM_VIEW_SCOPE:
            /* Показать окно осциллографа; при первом открытии добавить
             * каналы для всех выделенных элементов. */
            if (!st->hScope)
                st->hScope = scope_window_create(
                    GetModuleHandleW(NULL), hWnd, st->scope);
            if (st->ed->selCount > 0) {
                for (int i = 0; i < st->ed->selCount; i++) {
                    CircuitElm *e = st->sim->elms[st->ed->selection[i]];
                    scope_add_channel(st->scope, e, SCOPE_VOLTAGE);
                }
            }
            if (st->hScope) {
                ShowWindow(st->hScope, SW_SHOW);
                SetForegroundWindow(st->hScope);
            }
            break;
        case IDM_SCOPE_ADDV:
        case IDM_SCOPE_ADDI: {
            int sig = (id == IDM_SCOPE_ADDI) ? SCOPE_CURRENT : SCOPE_VOLTAGE;
            for (int i = 0; i < st->ed->selCount; i++) {
                CircuitElm *e = st->sim->elms[st->ed->selection[i]];
                scope_add_channel(st->scope, e, sig);
            }
            if (st->hScope)
                InvalidateRect(st->hScope, NULL, FALSE);
            break;
        }
        case IDM_SCOPE_CLEAR:
            scope_clear(st->scope);
            if (st->hScope)
                InvalidateRect(st->hScope, NULL, FALSE);
            break;
        case IDM_SCOPE_REMOVE:
            /* Удалить все каналы (простая очистка списка). */
            while (st->scope->channelCount > 0)
                scope_remove_channel(st->scope, 0);
            if (st->hScope)
                InvalidateRect(st->hScope, NULL, FALSE);
            break;
        case IDM_SCOPE_WINLONG:
            scope_set_time_range(st->scope,
                                 scope_time_range(st->scope) * 2.0);
            if (st->hScope)
                InvalidateRect(st->hScope, NULL, FALSE);
            break;
        case IDM_SCOPE_WINSHORT:
            scope_set_time_range(st->scope,
                                 scope_time_range(st->scope) / 2.0);
            if (st->hScope)
                InvalidateRect(st->hScope, NULL, FALSE);
            break;

        /* Меню «Файл». */
        case IDM_FILE_NEW:
            do_new(st, hWnd);
            break;
        case IDM_FILE_OPEN:
            do_open(st, hWnd);
            break;
        case IDM_FILE_SAVE:
            do_save(st, hWnd, 0);
            break;
        case IDM_FILE_SAVEAS:
            do_save(st, hWnd, 1);
            break;
        case IDM_FILE_EXIT:
            SendMessageW(hWnd, WM_CLOSE, 0, 0);
            break;

        /* Меню «Правка». */
        case IDM_EDIT_UNDO:
            editor_undo(st->ed);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_REDO:
            editor_redo(st->ed);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_COPY:
            editor_copy(st->ed);
            /* Дублируем в системный буфер обмена (между запусками). */
            if (st->ed->clipLen > 0)
                clipboard_set_text(hWnd, st->ed->clip);
            break;
        case IDM_EDIT_CUT:
            editor_cut(st->ed);
            if (st->ed->clipLen > 0)
                clipboard_set_text(hWnd, st->ed->clip);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_PASTE: {
            /* Если во внутреннем буфере пусто, берём системный. */
            if (st->ed->clipLen == 0) {
                char tmp[EDITOR_CLIP_MAX * 64];
                int n = clipboard_get_text(hWnd, tmp, sizeof(tmp));
                if (n > 0) {
                    memcpy(st->ed->clip, tmp, (size_t)n + 1);
                    st->ed->clipLen = n;
                }
            }
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hWnd, &p);
            int wx, wy;
            screen_to_world(st, p.x, p.y, &wx, &wy);
            editor_paste(st->ed, snap(wx, GRID_STEP), snap(wy, GRID_STEP));
            rebuild(st, hWnd);
            break;
        }
        case IDM_EDIT_DELETE:
            editor_delete_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_SELECTALL:
            editor_select_all(st->ed);
            invalidate_canvas(st, hWnd);
            break;
        case IDM_EDIT_ROTATE:
            editor_push_undo(st->ed);
            editor_rotate_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_FLIP:
            editor_push_undo(st->ed);
            editor_flip_selection(st->ed);
            rebuild(st, hWnd);
            break;
        case IDM_EDIT_PROPERTIES: {
            /* Редактировать параметры первого выделенного элемента. */
            if (st->ed->selCount > 0) {
                CircuitElm *e = st->sim->elms[st->ed->selection[0]];
                int pc = elm_param_count(e);
                if (pc > 0) {
                    editor_push_undo(st->ed);
                    for (int i = 0; i < pc; i++)
                        dialog_edit_param(hWnd, e, i);
                    rebuild(st, hWnd);
                }
            }
            break;
        }

        /* Меню «Справка». */
        case IDM_HELP_ABOUT:
            dialog_about(hWnd);
            break;
        case IDM_HELP_SHORTCUTS:
            dialog_shortcuts(hWnd);
            break;
        }
        update_status(st);
        return 0;
    }

    case WM_CLOSE:
        if (st && !confirm_save(st, hWnd))
            return 0;   /* пользователь отменил */
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hWnd, TIMER_SIMULATION);
        if (st) {
            if (st->hScope)
                DestroyWindow(st->hScope);
            if (st->hToolbarIml)
                ImageList_Destroy(st->hToolbarIml);
            scope_destroy(st->scope);
            editor_destroy(st->ed);
            sim_destroy(st->sim);
            free(st);
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
        }
        icons_shutdown();
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

/* ------------------------------------------------------------------ */
/* Создание окна                                                       */
/* ------------------------------------------------------------------ */

ATOM window_register_class(HINSTANCE hInstance, HICON hIcon, HICON hIconSm)
{
    WNDCLASSEXW wc = {0};

    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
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
        /* WS_CLIPCHILDREN: родитель не рисует поверх кнопок и строки
         * состояния — иначе они мерцают при частой перерисовке. */
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT,
        DEFAULT_WINDOW_W, DEFAULT_WINDOW_H,
        NULL, NULL, hInstance, NULL);

    if (hWnd == NULL)
        return NULL;

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    return hWnd;
}
