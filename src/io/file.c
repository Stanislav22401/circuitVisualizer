/*
 * io/file.c — реализация сохранения/загрузки файлов и буфера обмена.
 */
#include "io/file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/serialize.h"

/* Максимальный размер схемы в файле. */
#define FILE_BUF_MAX (1024 * 1024)

/* Прочитать весь файл в буфер (malloc). Возвращает NULL при ошибке. */
static char *read_file_utf8(const wchar_t *path, int *outLen)
{
    FILE *f = _wfopen(path, L"rb");
    if (!f)
        return NULL;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0 || size > FILE_BUF_MAX) {
        fclose(f);
        return NULL;
    }

    char *buf = (char *)malloc((size_t)size + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    buf[got] = '\0';
    fclose(f);
    if (outLen)
        *outLen = (int)got;
    return buf;
}

/* Записать UTF-8 буфер в файл. Возвращает 0 при успехе. */
static int write_file_utf8(const wchar_t *path, const char *text)
{
    FILE *f = _wfopen(path, L"wb");
    if (!f)
        return -1;
    size_t len = strlen(text);
    size_t wrote = fwrite(text, 1, len, f);
    fclose(f);
    return (wrote == len) ? 0 : -1;
}

int file_open_dialog(HWND hWnd, Document *doc)
{
    wchar_t name[MAX_PATH] = L"";
    if (doc->path[0])
        wcsncpy(name, doc->path, MAX_PATH - 1);

    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = hWnd;
    ofn.lpstrFilter = CIRCUIT_FILTER;
    ofn.lpstrFile   = name;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = CIRCUIT_EXT;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    if (!GetOpenFileNameW(&ofn))
        return 0;

    wcsncpy(doc->path, name, MAX_PATH - 1);
    doc->path[MAX_PATH - 1] = L'\0';
    return 1;
}

int file_save_dialog(HWND hWnd, Document *doc)
{
    wchar_t name[MAX_PATH] = L"";
    if (doc->path[0])
        wcsncpy(name, doc->path, MAX_PATH - 1);

    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = hWnd;
    ofn.lpstrFilter = CIRCUIT_FILTER;
    ofn.lpstrFile   = name;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = CIRCUIT_EXT;
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    if (!GetSaveFileNameW(&ofn))
        return 0;

    wcsncpy(doc->path, name, MAX_PATH - 1);
    doc->path[MAX_PATH - 1] = L'\0';
    return 1;
}

int file_load(CircuitSim *sim, const Document *doc)
{
    if (!doc->path[0])
        return -1;

    int len = 0;
    char *text = read_file_utf8(doc->path, &len);
    if (!text)
        return -1;

    int rc = sim_deserialize(sim, text);
    free(text);
    return rc;
}

int file_save(CircuitSim *sim, Document *doc)
{
    if (!doc->path[0])
        return -1;

    /* Оценка размера: по 256 байт на элемент + заголовок. */
    size_t cap = (size_t)(sim->elmCount + 1) * 256 + 64;
    char *buf = (char *)malloc(cap);
    if (!buf)
        return -1;

    sim_serialize(sim, buf, cap);
    int rc = write_file_utf8(doc->path, buf);
    free(buf);

    if (rc == 0)
        doc->modified = 0;
    return rc;
}

void file_update_title(HWND hWnd, const Document *doc)
{
    wchar_t title[MAX_PATH + 64];
    const wchar_t *name = doc->path[0] ? doc->path : L"Без имени";
    /* Показываем только имя файла, не полный путь. */
    const wchar_t *base = wcsrchr(name, L'\\');
    if (base)
        base++;
    else
        base = name;

    swprintf(title, MAX_PATH + 64, L"CircuitVisualizer — %ls%ls",
             base, doc->modified ? L" *" : L"");
    SetWindowTextW(hWnd, title);
}

/* ------------------------------------------------------------------ */
/* Буфер обмена                                                       */
/* ------------------------------------------------------------------ */

int clipboard_set_text(HWND hWnd, const char *utf8)
{
    if (!OpenClipboard(hWnd))
        return -1;

    EmptyClipboard();

    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (wlen <= 0) {
        CloseClipboard();
        return -1;
    }

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)wlen * sizeof(wchar_t));
    if (!hMem) {
        CloseClipboard();
        return -1;
    }

    wchar_t *dst = (wchar_t *)GlobalLock(hMem);
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, dst, wlen);
    GlobalUnlock(hMem);

    SetClipboardData(CF_UNICODETEXT, hMem);
    CloseClipboard();
    return 0;
}

int clipboard_get_text(HWND hWnd, char *buf, int maxLen)
{
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT))
        return -1;
    if (!OpenClipboard(hWnd))
        return -1;

    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (!h) {
        CloseClipboard();
        return -1;
    }

    wchar_t *src = (wchar_t *)GlobalLock(h);
    if (!src) {
        CloseClipboard();
        return -1;
    }

    int n = WideCharToMultiByte(CP_UTF8, 0, src, -1, buf, maxLen, NULL, NULL);
    GlobalUnlock(h);
    CloseClipboard();
    return (n > 0) ? n - 1 : -1;
}
