/*
 * render/gfx_gdi.c — бэкенд рисования на GDI (Win32).
 *
 * Реализует абстракцию Gfx (core/gfx.h) поверх HDC. Применяет масштаб
 * и сдвиг «мир -> экран», хранит текущие перо/кисть/шрифт.
 */
#include <windows.h>
#include <stdlib.h>
#include <math.h>

#include "core/gfx.h"
#include "render/gfx_gdi.h"

/* Состояние, сохраняемое при save()/restore(). */
typedef struct GfxGdiState {
    COLORREF pen;
    int      penWidth;
    COLORREF brush;
    int      fontSize;
    int      bold;
} GfxGdiState;

static COLORREF gfx_to_colorref(GfxColor c)
{
    /* GfxColor: 0xRRGGBB -> COLORREF: 0x00BBGGRR */
    return RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

/* Преобразование мировой координаты по оси X/Y. */
static int sx(Gfx *g, int x) { return (int)(x * g->scale) + g->originX; }
static int sy(Gfx *g, int y) { return (int)(y * g->scale) + g->originY; }

static void gdi_set_color(Gfx *g, GfxColor c)
{
    HDC hdc = (HDC)g->ctx;
    g->color = c;
    COLORREF cr = gfx_to_colorref(c);
    SetTextColor(hdc, cr);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HPEN pen = CreatePen(PS_SOLID, (int)(g->lineWidth + 0.5), cr);
    DeleteObject(SelectObject(hdc, pen));
}

static void gdi_set_line_width(Gfx *g, double w)
{
    g->lineWidth = w;
    gdi_set_color(g, g->color);   /* пересоздаём перо */
}

static void gdi_set_font(Gfx *g, int size, int bold)
{
    HDC hdc = (HDC)g->ctx;
    g->fontSize = size;
    g->bold = bold;
    HFONT font = CreateFontW(size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                             0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Consolas");
    DeleteObject(SelectObject(hdc, font));
}

static void gdi_draw_line(Gfx *g, int x1, int y1, int x2, int y2)
{
    HDC hdc = (HDC)g->ctx;
    MoveToEx(hdc, sx(g, x1), sy(g, y1), NULL);
    LineTo(hdc, sx(g, x2), sy(g, y2));
}

static void gdi_draw_rect(Gfx *g, int x, int y, int w, int h)
{
    HDC hdc = (HDC)g->ctx;
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, sx(g, x), sy(g, y), sx(g, x + w), sy(g, y + h));
}

static void gdi_fill_rect(Gfx *g, int x, int y, int w, int h)
{
    HDC hdc = (HDC)g->ctx;
    RECT r;
    r.left = sx(g, x); r.top = sy(g, y);
    r.right = sx(g, x + w); r.bottom = sy(g, y + h);
    HBRUSH br = CreateSolidBrush(gfx_to_colorref(g->color));
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

static void gdi_draw_oval(Gfx *g, int x, int y, int w, int h)
{
    HDC hdc = (HDC)g->ctx;
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Ellipse(hdc, sx(g, x), sy(g, y), sx(g, x + w), sy(g, y + h));
}

static void gdi_fill_oval(Gfx *g, int x, int y, int w, int h)
{
    HDC hdc = (HDC)g->ctx;
    HBRUSH br = CreateSolidBrush(gfx_to_colorref(g->color));
    HBRUSH old = (HBRUSH)SelectObject(hdc, br);
    HPEN pen = CreatePen(PS_SOLID, 1, gfx_to_colorref(g->color));
    HPEN oldpen = (HPEN)SelectObject(hdc, pen);
    Ellipse(hdc, sx(g, x), sy(g, y), sx(g, x + w), sy(g, y + h));
    SelectObject(hdc, old);
    SelectObject(hdc, oldpen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void gdi_draw_polyline(Gfx *g, const int *xs, const int *ys, int n)
{
    if (n < 2)
        return;
    HDC hdc = (HDC)g->ctx;
    POINT *pts = (POINT *)malloc((size_t)n * sizeof(POINT));
    for (int i = 0; i < n; i++) {
        pts[i].x = sx(g, xs[i]);
        pts[i].y = sy(g, ys[i]);
    }
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Polyline(hdc, pts, n);
    free(pts);
}

static void gdi_fill_polygon(Gfx *g, const int *xs, const int *ys, int n)
{
    if (n < 3)
        return;
    HDC hdc = (HDC)g->ctx;
    POINT *pts = (POINT *)malloc((size_t)n * sizeof(POINT));
    for (int i = 0; i < n; i++) {
        pts[i].x = sx(g, xs[i]);
        pts[i].y = sy(g, ys[i]);
    }
    HBRUSH br = CreateSolidBrush(gfx_to_colorref(g->color));
    HBRUSH old = (HBRUSH)SelectObject(hdc, br);
    Polygon(hdc, pts, n);
    SelectObject(hdc, old);
    DeleteObject(br);
    free(pts);
}

static void gdi_draw_string(Gfx *g, const char *s, int x, int y)
{
    HDC hdc = (HDC)g->ctx;
    SetBkMode(hdc, TRANSPARENT);
    /* s — UTF-8; переводим в широкую строку. */
    wchar_t wbuf[256];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wbuf, 256);
    if (n > 0)
        TextOutW(hdc, sx(g, x), sy(g, y), wbuf, n - 1);
}

static int gdi_text_width(Gfx *g, const char *s)
{
    HDC hdc = (HDC)g->ctx;
    wchar_t wbuf[256];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wbuf, 256);
    if (n <= 0)
        return 0;
    SIZE sz;
    GetTextExtentPoint32W(hdc, wbuf, n - 1, &sz);
    return (int)(sz.cx / (g->scale == 0 ? 1 : g->scale));
}

static void gdi_save(Gfx *g)
{
    GfxGdiState *st = (GfxGdiState *)malloc(sizeof(GfxGdiState));
    st->pen = gfx_to_colorref(g->color);
    st->penWidth = (int)(g->lineWidth + 0.5);
    st->brush = 0;
    st->fontSize = g->fontSize;
    st->bold = g->bold;
    g->savedState = st;
}

static void gdi_restore(Gfx *g)
{
    if (!g->savedState)
        return;
    GfxGdiState *st = (GfxGdiState *)g->savedState;
    g->lineWidth = st->penWidth;
    gdi_set_font(g, st->fontSize, st->bold);
    gdi_set_color(g, (GfxColor)(((st->pen & 0xFF) << 16) |
                                (st->pen & 0xFF00) |
                                ((st->pen >> 16) & 0xFF)));
    free(st);
    g->savedState = NULL;
}

Gfx *gfx_gdi_create(HDC hdc)
{
    Gfx *g = (Gfx *)calloc(1, sizeof(Gfx));
    g->ctx = hdc;
    g->scale = 1.0;
    g->originX = 0;
    g->originY = 0;
    g->color = GFX_BLACK;
    g->lineWidth = 1.0;
    g->fontSize = 12;

    g->setColor = gdi_set_color;
    g->setLineWidth = gdi_set_line_width;
    g->setFont = gdi_set_font;
    g->drawLine = gdi_draw_line;
    g->drawRect = gdi_draw_rect;
    g->fillRect = gdi_fill_rect;
    g->drawOval = gdi_draw_oval;
    g->fillOval = gdi_fill_oval;
    g->drawPolyline = gdi_draw_polyline;
    g->fillPolygon = gdi_fill_polygon;
    g->drawString = gdi_draw_string;
    g->textWidth = gdi_text_width;
    g->save = gdi_save;
    g->restore = gdi_restore;

    gdi_set_color(g, GFX_BLACK);
    gdi_set_font(g, 12, 0);
    return g;
}

void gfx_gdi_destroy(Gfx *g)
{
    if (!g)
        return;
    /* Удаляем текущие перо и шрифт, выбранные в DC. DeleteObject нельзя
     * вызывать для объекта, выбранного в DC, поэтому сначала возвращаем
     * стоковые объекты, затем удаляем свои. Без этого каждый кадр утекало
     * бы по одному перу и шрифту: DeleteDC выбранные объекты не удаляет,
     * а лимит GDI-объектов на процесс (~10000) быстро исчерпывается. */
    HDC hdc = (HDC)g->ctx;
    if (hdc) {
        HGDIOBJ pen = GetCurrentObject(hdc, OBJ_PEN);
        HGDIOBJ font = GetCurrentObject(hdc, OBJ_FONT);
        SelectObject(hdc, GetStockObject(BLACK_PEN));
        SelectObject(hdc, GetStockObject(SYSTEM_FONT));
        /* Стоковые объекты удалять нельзя. */
        if (pen && pen != GetStockObject(BLACK_PEN) &&
            pen != GetStockObject(WHITE_PEN) && pen != GetStockObject(NULL_PEN))
            DeleteObject(pen);
        if (font && font != GetStockObject(SYSTEM_FONT) &&
            font != GetStockObject(DEFAULT_GUI_FONT) &&
            font != GetStockObject(ANSI_FIXED_FONT) &&
            font != GetStockObject(ANSI_VAR_FONT) &&
            font != GetStockObject(OEM_FIXED_FONT) &&
            font != GetStockObject(SYSTEM_FIXED_FONT) &&
            font != GetStockObject(DEVICE_DEFAULT_FONT))
            DeleteObject(font);
    }
    free(g->savedState);
    free(g);
}
