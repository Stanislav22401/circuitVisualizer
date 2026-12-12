/*
 * ui/dialog.c — модальный диалог ввода параметра компонента
 * и справочные диалоги.
 */
#include "app.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "core/elm.h"

/* Контекст диалога: элемент и индекс параметра. */
typedef struct ParamCtx {
    CircuitElm *elm;
    int         paramIndex;
    int         result;      /* 1 — OK, 0 — отмена */
    double      value;
} ParamCtx;

/* Диалоговая процедура ввода параметра. */
static INT_PTR CALLBACK ParamDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    ParamCtx *ctx = (ParamCtx *)GetWindowLongPtrW(hDlg, GWLP_USERDATA);

    switch (msg) {
    case WM_INITDIALOG: {
        ctx = (ParamCtx *)lParam;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)ctx);

        /* Заголовок и подписи. */
        SetWindowTextW(hDlg, L"Параметр компонента");
        /* Подпись: имя параметра (UTF-8 -> wide). */
        const char *name = elm_param_name(ctx->elm, ctx->paramIndex);
        wchar_t wname[128];
        MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 128);
        SetDlgItemTextW(hDlg, IDC_PARAM_LABEL, wname);

        const char *unit = elm_param_unit(ctx->elm, ctx->paramIndex);
        wchar_t wunit[64];
        MultiByteToWideChar(CP_UTF8, 0, unit, -1, wunit, 64);
        SetDlgItemTextW(hDlg, IDC_PARAM_UNIT, wunit);

        /* Текущее значение. */
        double v = elm_param_get(ctx->elm, ctx->paramIndex);
        wchar_t wval[64];
        swprintf(wval, 64, L"%.10g", v);
        SetDlgItemTextW(hDlg, IDC_PARAM_EDIT, wval);

        /* Фокус и выделение текста. */
        HWND hEdit = GetDlgItem(hDlg, IDC_PARAM_EDIT);
        SetFocus(hEdit);
        SendMessageW(hEdit, EM_SETSEL, 0, -1);
        return FALSE;   /* фокус задан вручную */
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDOK:
        case IDC_PARAM_OK: {
            if (!ctx)
                break;
            wchar_t wbuf[64];
            GetDlgItemTextW(hDlg, IDC_PARAM_EDIT, wbuf, 64);
            /* Заменяем запятую на точку (локальный разделитель). */
            for (wchar_t *p = wbuf; *p; p++)
                if (*p == L',') *p = L'.';
            double val = wcstod(wbuf, NULL);
            ctx->value = val;
            ctx->result = 1;
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        case IDCANCEL:
        case IDC_PARAM_CANCEL:
            if (ctx)
                ctx->result = 0;
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        default:
            break;
        }
        return FALSE;

    case WM_CLOSE:
        if (ctx)
            ctx->result = 0;
        EndDialog(hDlg, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

/* Показать диалог редактирования параметра i элемента.
 * Возвращает 1, если значение изменено. */
int dialog_edit_param(HWND hWnd, CircuitElm *elm, int paramIndex)
{
    ParamCtx ctx = {0};
    ctx.elm = elm;
    ctx.paramIndex = paramIndex;
    ctx.result = 0;

    INT_PTR rc = DialogBoxParamW(GetModuleHandleW(NULL),
                                 MAKEINTRESOURCEW(IDD_PARAM),
                                 hWnd, ParamDlgProc, (LPARAM)&ctx);
    if (rc == IDOK && ctx.result) {
        elm_param_set(elm, paramIndex, ctx.value);
        return 1;
    }
    return 0;
}

/* Диалог «О программе». */
void dialog_about(HWND hWnd)
{
    MessageBoxW(hWnd,
        L"CircuitVisualizer " APP_VERSION L"\n\n"
        L"Симулятор электрических схем.\n"
        L"Написан на C с использованием Win32 API.\n\n"
        L"Математика расчёта основана на CircuitJS1\n"
        L"(Paul Falstad, Iain Sharp).\n\n"
        L"GNU General Public License v2+",
        L"О программе", MB_ICONINFORMATION | MB_OK);
}

/* Диалог «Горячие клавиши». */
void dialog_shortcuts(HWND hWnd)
{
    MessageBoxW(hWnd,
        L"Горячие клавиши:\n\n"
        L"  Ctrl+N / Ctrl+O / Ctrl+S  — файл\n"
        L"  Ctrl+Z / Ctrl+Y           — отмена / повтор\n"
        L"  Ctrl+C / Ctrl+V           — копировать / вставить\n"
        L"  Ctrl+A                    — выделить всё\n"
        L"  Delete                    — удалить\n"
        L"  R / F                     — повернуть / отразить\n"
        L"  Space                     — запуск / стоп\n"
        L"  Esc                       — выход из режима добавления / сброс\n"
        L"  H                         — показать значения\n"
        L"  Колесо мыши               — масштаб\n"
        L"  Средняя кнопка            — панорамирование\n"
        L"  Двойной клик              — параметры компонента\n"
        L"  Правый клик               — контекстное меню\n"
        L"  Протягивание по пустому   — выделить рамкой (Ctrl — добавить)\n"
        L"  Потянуть за конец элемента— изменить размер/ориентацию\n\n"
        L"Добавление элементов:\n"
        L"  Меню «Рисовать» или кнопка панели включает режим добавления.\n"
        L"  Режим «залипающий»: можно ставить подряд много элементов,\n"
        L"  пока не нажать Esc.",
        L"Горячие клавиши", MB_ICONINFORMATION | MB_OK);
}
