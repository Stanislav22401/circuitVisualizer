/*
 * render/icons.c — декодирование PNG-иконок из ресурсов через GDI+.
 */
#include "render/icons.h"

#include <stdlib.h>

#include <objidl.h>
#include <gdiplus.h>
#include <gdiplus/gdiplusflat.h>

static ULONG_PTR g_gdiplusToken;
static int       g_gdiplusReady;

void icons_init(void)
{
    if (g_gdiplusReady)
        return;
    GdiplusStartupInput in = {1, NULL, FALSE, FALSE};
    if (GdiplusStartup(&g_gdiplusToken, &in, NULL) == 0)
        g_gdiplusReady = 1;
}

void icons_shutdown(void)
{
    if (g_gdiplusReady) {
        GdiplusShutdown(g_gdiplusToken);
        g_gdiplusReady = 0;
    }
}

/* Загрузить RCDATA-ресурс в память (malloc). Возвращает буфер и размер. */
static void *load_resource(HINSTANCE hInst, int resId, DWORD *outSize)
{
    HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(resId),
                               MAKEINTRESOURCEW(10 /* RT_RCDATA */));
    if (!hRes)
        return NULL;
    HGLOBAL hGlob = LoadResource(hInst, hRes);
    if (!hGlob)
        return NULL;
    DWORD size = SizeofResource(hInst, hRes);
    void *src = LockResource(hGlob);
    if (!src || size == 0)
        return NULL;
    void *buf = malloc(size);
    if (!buf)
        return NULL;
    memcpy(buf, src, size);
    *outSize = size;
    return buf;
}

/* Создать GDI+ Bitmap из буфера в памяти. */
static GpBitmap *bitmap_from_memory(void *data, DWORD size)
{
    /* IStream поверх памяти. */
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hMem)
        return NULL;
    void *dst = GlobalLock(hMem);
    memcpy(dst, data, size);
    GlobalUnlock(hMem);

    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(hMem, TRUE, &stream) != S_OK) {
        GlobalFree(hMem);
        return NULL;
    }

    GpBitmap *bmp = NULL;
    GdipCreateBitmapFromStream(stream, &bmp);
    stream->lpVtbl->Release(stream);
    return bmp;
}

HBITMAP icons_load_bitmap(HINSTANCE hInst, int resId, int size)
{
    if (!g_gdiplusReady)
        icons_init();
    if (!g_gdiplusReady)
        return NULL;

    DWORD rsize = 0;
    void *data = load_resource(hInst, resId, &rsize);
    if (!data)
        return NULL;

    GpBitmap *bmp = bitmap_from_memory(data, rsize);
    free(data);
    if (!bmp)
        return NULL;

    /* Масштабируем до нужного размера. */
    GpBitmap *scaled = NULL;
    GdipCreateBitmapFromScan0(size, size, 0, PixelFormat32bppARGB, NULL, &scaled);
    if (scaled) {
        GpGraphics *graphics = NULL;
        GdipGetImageGraphicsContext((GpImage *)scaled, &graphics);
        if (graphics) {
            GdipSetInterpolationMode(graphics, InterpolationModeHighQualityBicubic);
            GdipDrawImageRectI(graphics, (GpImage *)bmp, 0, 0, size, size);
            GdipDeleteGraphics(graphics);
        }
        GdipDisposeImage((GpImage *)bmp);
        bmp = scaled;
    }

    HBITMAP hbmp = NULL;
    GdipCreateHBITMAPFromBitmap(bmp, &hbmp, 0);
    GdipDisposeImage((GpImage *)bmp);
    return hbmp;
}

HIMAGELIST icons_create_imagelist(HINSTANCE hInst, const int *ids,
                                  int count, int size)
{
    /* ILC_COLOR32 без ILC_MASK: PNG-иконки содержат alpha-канал, и для
     * 32-битных изображений прозрачность берётся из alpha. Флаг ILC_MASK
     * заставлял бы строить ещё и 1-битную маску, что даёт артефакты по
     * краям (двойная обводка) при перерисовке кнопки в «горячем» состоянии. */
    HIMAGELIST himl = ImageList_Create(size, size, ILC_COLOR32, 0, count);
    if (!himl)
        return NULL;

    for (int i = 0; i < count; i++) {
        HBITMAP hbmp = icons_load_bitmap(hInst, ids[i], size);
        if (hbmp) {
            ImageList_Add(himl, hbmp, NULL);
            DeleteObject(hbmp);
        }
    }
    return himl;
}
