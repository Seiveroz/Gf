/* Dungeon Flicker (Fa) — Windows front-end (Win32 + GDI + Uniscribe).
 * Persian (RTL) text is rendered through Uniscribe so letters shape and
 * join correctly. The game core lives in game_logic.c.
 *
 * Robustness: every paint is wrapped in SEH so a graphics fault never kills
 * the game; any fault is logged to %TEMP%\DungeonFlicker.log and rendering
 * falls back to safe GDI text. An unhandled-exception filter logs too. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <usp10.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include "game_logic.h"

static HWND g_hwnd;
static int  g_dragX, g_dragY;

/* ---------------- layout ---------------- */
#define TILE      48
#define WIN_W     640
#define WIN_H     560
#define GRID_OX   80
#define GRID_OY   84
#define GRID_PX   (GRID_W*TILE)     /* 480 */
#define GRID_PY   (GRID_H*TILE)     /* 384 */

/* ---------------- colors ---------------- */
#define CLR_BG       RGB(18, 22, 32)
#define CLR_PANEL    RGB(28, 34, 48)
#define CLR_GRID     RGB(40, 48, 66)
#define CLR_GRID_ALT RGB(46, 55, 76)
#define CLR_BORDER   RGB(90, 105, 135)
#define CLR_WALL     RGB(60, 72, 98)
#define CLR_HERO     RGB(70, 170, 255)
#define CLR_HERO_DK  RGB(30, 90, 160)
#define CLR_RAT      RGB(150, 120, 95)
#define CLR_SKEL     RGB(210, 210, 205)
#define CLR_GOLEM    RGB(120, 90, 70)
#define CLR_BOSS     RGB(200, 60, 60)
#define CLR_HEAL     RGB(70, 220, 110)
#define CLR_GOLD     RGB(255, 205, 70)
#define CLR_HPBAR    RGB(230, 80, 80)
#define CLR_HPBAR_OK RGB(90, 210, 110)
#define CLR_TEXT     RGB(235, 240, 250)
#define CLR_TEXT_DIM RGB(160, 170, 190)
#define CLR_STAIRS   RGB(120, 200, 255)
#define CLR_BANNER   RGB(255, 214, 90)

static Game g_game;
static HFONT hFontTitle, hFontBig, hFont, hFontSmall;
static HDC  g_bufDC;      /* back buffer */
static HBITMAP g_bufBmp, g_bufOld;

static int g_render_error = 0;   /* becomes 1 after a graphics fault -> safe text */

/* ---------------- animation state ---------------- */
typedef struct { float x, y; DWORD start; int active; wchar_t text[32]; } FloatText;
#define MAX_FLOAT 24
static FloatText g_float[MAX_FLOAT];
static int g_floatN = 0;

static int g_animFromX, g_animFromY, g_animActive = 0;
static DWORD g_animStart = 0;
#define ANIM_MS 130

static wchar_t g_banner[96];   /* current bottom banner */
static DWORD g_bannerStart = 0;

/* ---------------- logging ---------------- */
static void logmsg(const wchar_t *fmt, ...) {
    wchar_t buf[512];
    va_list ap; va_start(ap, fmt);
    vswprintf(buf, 512, fmt, ap);
    va_end(ap);
    wchar_t p[MAX_PATH];
    GetTempPathW(MAX_PATH, p);
    wcscat(p, L"DungeonFlicker.log");
    HANDLE f = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr;
        wchar_t line[600];
        wsprintfW(line, L"[%lu] %s\r\n", (unsigned long)GetTickCount(), buf);
        WriteFile(f, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &wr, NULL);
        CloseHandle(f);
    }
}

static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
    logmsg(L"UNHANDLED EXCEPTION code=0x%08X at 0x%p",
           (unsigned int)ep->ExceptionRecord->ExceptionCode,
           ep->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;   /* let the OS finish, but we've logged */
}

/* ---------------- helpers ---------------- */

/* ASCII digit -> Persian (Arabic-Indic) digit */
static void fa_digits(const wchar_t *src, wchar_t *dst, int max) {
    int i = 0, o = 0;
    while (src[i] && o < max - 1) {
        if (src[i] >= L'0' && src[i] <= L'9') dst[o++] = (wchar_t)(0x06F0 + (src[i] - L'0'));
        else dst[o++] = src[i];
        i++;
    }
    dst[o] = 0;
}

static void fill_rect_color(HDC dc, int l, int t, int r, int b, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT rc = { l, t, r, b };
    FillRect(dc, &rc, br);
    DeleteObject(br);
}
static void ellipse_color(HDC dc, int x1, int y1, int x2, int y2, COLORREF fill, COLORREF pen) {
    HBRUSH b = CreateSolidBrush(fill);
    HPEN   p = CreatePen(PS_SOLID, 1, pen);
    if (!b || !p) { if (b) DeleteObject(b); if (p) DeleteObject(p); return; }
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    Ellipse(dc, x1, y1, x2, y2);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}
static void rect_color(HDC dc, int l, int t, int r, int b, COLORREF fill, COLORREF pen) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN   pe = CreatePen(PS_SOLID, 1, pen);
    if (!br || !pe) { if (br) DeleteObject(br); if (pe) DeleteObject(pe); return; }
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pe);
    Rectangle(dc, l, t, r, b);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pe);
}

/* Draw Persian (RTL) text. Uses Uniscribe; falls back to plain GDI if a
 * graphics fault happened earlier (g_render_error). align:
 *   bit0 right, bit1 center-h, bit2 center-v */
static void draw_text(HDC dc, int x, int y, COLORREF col, HFONT font,
                      const wchar_t *text, int align, int forceRTL) {
    if (!text || !text[0]) return;
    if (!font) font = hFont;

    if (g_render_error) {
        HFONT old = SelectObject(dc, font);
        SetTextColor(dc, col);
        SetBkMode(dc, TRANSPARENT);
        RECT rc = { 0, 0, WIN_W, WIN_H };
        UINT fl = DT_NOPREFIX | DT_SINGLELINE;
        if (forceRTL) fl |= DT_RTLREADING;
        if (align & 1) fl |= DT_RIGHT;
        else if (align & 2) fl |= DT_CENTER;
        if (align & 4) fl |= DT_VCENTER;
        DrawTextW(dc, text, -1, &rc, fl);
        SelectObject(dc, old);
        return;
    }

    HFONT old = SelectObject(dc, font);
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    SCRIPT_STRING_ANALYSIS ssa = NULL;
    DWORD flags = SSA_GLYPHS | SSA_FALLBACK;
    if (forceRTL) flags |= SSA_RTL;
    HRESULT hr = ScriptStringAnalyse(dc, text, (int)wcslen(text), 0, -1, flags,
                                     0, NULL, NULL, NULL, NULL, NULL, &ssa);
    if (SUCCEEDED(hr) && ssa) {
        const SIZE *sz = ScriptString_pSize(ssa);
        int cx = x, cy = y;
        if (sz) {
            if (align & 1) cx = x - sz->cx;
            if (align & 2) cx = x - sz->cx / 2;
            if (align & 4) cy = y - sz->cy / 2;
        }
        RECT rc = { 0, 0, WIN_W, WIN_H };
        ScriptStringOut(ssa, cx, cy, ETO_CLIPPED, &rc, 0, 0, FALSE);
        ScriptStringFree(ssa);
    } else {
        /* uniscribe failed -> plain fallback for this string */
        RECT rc = { 0, 0, WIN_W, WIN_H };
        UINT fl = DT_NOPREFIX | DT_SINGLELINE;
        if (forceRTL) fl |= DT_RTLREADING;
        if (align & 1) fl |= DT_RIGHT;
        else if (align & 2) fl |= DT_CENTER;
        if (align & 4) fl |= DT_VCENTER;
        DrawTextW(dc, text, -1, &rc, fl);
    }
    SelectObject(dc, old);
}

static void cell_rect(int cx, int cy, RECT *r) {
    r->left = GRID_OX + cx * TILE;
    r->top = GRID_OY + cy * TILE;
    r->right = r->left + TILE;
    r->bottom = r->top + TILE;
}
static void hero_px(int *px, int *py) {
    *px = GRID_OX + g_game.hero.x * TILE + TILE / 2;
    *py = GRID_OY + g_game.hero.y * TILE + TILE / 2;
}

/* ---------------- rendering ---------------- */

static void draw_grid(HDC dc) {
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            RECT r; cell_rect(x, y, &r);
            COLORREF c = ((x + y) % 2) ? CLR_GRID_ALT : CLR_GRID;
            if (g_game.tile[y][x] == TILE_WALL) c = CLR_WALL;
            fill_rect_color(dc, r.left, r.top, r.right, r.bottom, c);
        }
    }
}

static void draw_stairs(HDC dc) {
    int cx = g_game.goal_x, cy = g_game.goal_y;
    RECT r; cell_rect(cx, cy, &r);
    int lx = r.left + 10, rx = r.right - 10;
    int ty = r.top + 10, by = r.bottom - 10;
    if (g_game.stairs_unlocked) {
        int n = 4;
        for (int i = 0; i < n; i++) {
            int x0 = lx + (rx - lx) * i / n;
            int x1 = lx + (rx - lx) * (i + 1) / n;
            int y0 = ty + (by - ty) * (n - 1 - i) / n;
            int y1 = ty + (by - ty) * (n - i) / n;
            fill_rect_color(dc, x0, y0, x1, y1, CLR_STAIRS);
        }
    } else {
        /* locked padlock */
        fill_rect_color(dc, lx, ty, rx, by, RGB(70, 82, 110));
        HPEN pe = CreatePen(PS_SOLID, 4, CLR_TEXT_DIM);
        if (pe) {
            HGDIOBJ op = SelectObject(dc, pe);
            Arc(dc, lx + 10, ty + 2, rx - 10, ty + 20, lx + 14, ty + 11, rx - 14, ty + 11);
            SelectObject(dc, op);
            DeleteObject(pe);
        }
        fill_rect_color(dc, lx + 6, ty + 10, rx - 6, by - 6, CLR_BORDER);
        fill_rect_color(dc, (lx + rx) / 2 - 3, ty + 16, (lx + rx) / 2 + 3, ty + 23, CLR_TEXT);
    }
}

static void draw_items(HDC dc) {
    for (int i = 0; i < g_game.item_count; i++) {
        Item *it = &g_game.items[i];
        if (!it->alive) continue;
        RECT r; cell_rect(it->x, it->y, &r);
        int cx = r.left + TILE / 2, cy = r.top + TILE / 2;
        if (it->type == ITEM_HEAL) {
            ellipse_color(dc, cx - 10, cy - 10, cx + 10, cy + 10, CLR_HEAL, RGB(30, 130, 60));
            fill_rect_color(dc, cx - 4, cy - 6, cx + 4, cy + 6, RGB(240, 255, 244));
            fill_rect_color(dc, cx - 6, cy - 4, cx + 6, cy + 4, RGB(240, 255, 244));
        } else {
            ellipse_color(dc, cx - 10, cy - 10, cx + 10, cy + 10, CLR_GOLD, RGB(150, 110, 20));
            ellipse_color(dc, cx - 6, cy - 6, cx + 6, cy + 6, RGB(120, 85, 10), RGB(120, 85, 10));
        }
    }
}

static COLORREF monster_color(int kind) {
    switch (kind) {
        case M_SKELETON: return CLR_SKEL;
        case M_GOLEM:    return CLR_GOLEM;
        case M_BOSS:     return CLR_BOSS;
        default:         return CLR_RAT;
    }
}

static void draw_monsters(HDC dc) {
    for (int i = 0; i < g_game.monster_count; i++) {
        Monster *m = &g_game.monsters[i];
        if (!m->alive) continue;
        RECT r; cell_rect(m->x, m->y, &r);
        int cx = r.left + TILE / 2, cy = r.top + TILE / 2;
        int rad = (m->kind == M_BOSS) ? 17 : (m->kind == M_GOLEM ? 15 : (m->kind == M_SKELETON ? 13 : 11));
        ellipse_color(dc, cx - rad, cy - rad, cx + rad, cy + rad, monster_color(m->kind), RGB(20, 20, 26));
        COLORREF eye = (m->kind == M_BOSS) ? RGB(255, 200, 30) : RGB(30, 30, 30);
        ellipse_color(dc, cx - rad / 2 - 4, cy - 5, cx - rad / 2 + 1, cy + 1, RGB(250, 250, 250), RGB(250, 250, 250));
        ellipse_color(dc, cx + rad / 2 - 1, cy - 5, cx + rad / 2 + 4, cy + 1, RGB(250, 250, 250), RGB(250, 250, 250));
        ellipse_color(dc, cx - rad / 2 - 3, cy - 4, cx - rad / 2, cy, eye, eye);
        ellipse_color(dc, cx + rad / 2, cy - 4, cx + rad / 2 + 3, cy, eye, eye);
        /* hp micro-bar */
        float f = (float)m->hp / (float)m->maxhp;
        if (f < 0) f = 0; if (f > 1) f = 1;
        int bw = 30;
        fill_rect_color(dc, cx - bw / 2 - 1, r.top + 3, cx + bw / 2 + 1, r.top + 8, RGB(40, 40, 40));
        fill_rect_color(dc, cx - bw / 2, r.top + 4, cx - bw / 2 + (int)(bw * f), r.top + 7, CLR_HPBAR_OK);
    }
}

static void draw_hero(HDC dc) {
    int px, py; hero_px(&px, &py);
    if (g_animActive) {
        DWORD now = GetTickCount();
        DWORD dt = now - g_animStart;
        float t = dt / (float)ANIM_MS;
        if (t > 1) t = 1;
        t = 1 - (1 - t) * (1 - t);
        px = g_animFromX + (int)((px - g_animFromX) * t);
        py = g_animFromY + (int)((py - g_animFromY) * t);
        if (dt >= ANIM_MS) g_animActive = 0;
    }
    ellipse_color(dc, px - 16, py - 16, px + 16, py + 16, RGB(40, 90, 140), RGB(40, 90, 140));
    ellipse_color(dc, px - 12, py - 12, px + 12, py + 12, CLR_HERO, CLR_HERO_DK);
    /* sword */
    HPEN wp = CreatePen(PS_SOLID, 2, RGB(240, 250, 255));
    if (wp) {
        HGDIOBJ op = SelectObject(dc, wp);
        MoveToEx(dc, px + 6, py - 9, NULL);
        LineTo(dc, px + 12, py - 15);
        LineTo(dc, px + 9, py - 6);
        LineTo(dc, px + 6, py - 9);
        SelectObject(dc, op);
        DeleteObject(wp);
    }
}

static void draw_float_texts(HDC dc) {
    DWORD now = GetTickCount();
    for (int i = 0; i < g_floatN; i++) {
        FloatText *f = &g_float[i];
        if (!f->active) continue;
        DWORD age = now - f->start;
        if (age > 900) { f->active = 0; continue; }
        float t = age / 900.0f;
        int y = (int)(f->y - t * 26);
        COLORREF col = RGB((t > 0.5 ? 80 : 255), 255, (t > 0.5 ? 80 : 120));
        draw_text(dc, (int)f->x, y, col, hFontSmall, f->text, 2, 0);
    }
}

static void draw_hud(HDC dc) {
    rect_color(dc, 8, 8, WIN_W - 8, 74, CLR_PANEL, CLR_BORDER);

    wchar_t tmp[64], fa[64];
    draw_text(dc, 24, 18, CLR_TEXT_DIM, hFontSmall, L"جان", 0, 1);
    int hpw = 180;
    int hx = 24, hy = 40;
    float f = (float)g_game.hero.hp / (float)g_game.hero.maxhp;
    if (f < 0) f = 0; if (f > 1) f = 1;
    COLORREF hc = f > 0.4f ? CLR_HPBAR_OK : CLR_HPBAR;
    fill_rect_color(dc, hx - 1, hy - 1, hx + hpw + 1, hy + 14, RGB(60, 30, 30));
    fill_rect_color(dc, hx, hy, hx + (int)(hpw * f), hy + 12, hc);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.hp, g_game.hero.maxhp);
    fa_digits(tmp, fa, 64);
    draw_text(dc, hx + hpw / 2, hy + 6, CLR_TEXT, hFontSmall, fa, 6, 0);

    draw_text(dc, WIN_W / 2, 18, CLR_TEXT_DIM, hFontSmall, L"طبقه", 2, 1);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.floor, MAX_FLOOR);
    fa_digits(tmp, fa, 64);
    draw_text(dc, WIN_W / 2, 42, CLR_TEXT, hFont, fa, 2, 1);

    draw_text(dc, WIN_W - 24, 18, CLR_TEXT_DIM, hFontSmall, L"سکه", 1, 1);
    swprintf(tmp, 64, L"%d", g_game.hero.gold);
    fa_digits(tmp, fa, 64);
    draw_text(dc, WIN_W - 24, 42, CLR_GOLD, hFont, fa, 1, 1);

    draw_text(dc, 150, 18, CLR_TEXT_DIM, hFontSmall, L"حمله", 0, 1);
    swprintf(tmp, 64, L"%d", g_game.hero.atk);
    fa_digits(tmp, fa, 64);
    draw_text(dc, 188, 42, CLR_TEXT, hFontSmall, fa, 1, 1);
}

static void draw_banner(HDC dc) {
    if (!g_banner[0]) return;
    DWORD age = GetTickCount() - g_bannerStart;
    if (age > 5000) { g_banner[0] = 0; return; }
    int fade = (age > 4300) ? (int)(255 * (5000 - age) / 700) : 255;
    if (fade < 0) fade = 0;
    COLORREF col = RGB(255 * fade / 255, 214 * fade / 255, 90 * fade / 255);
    draw_text(dc, WIN_W / 2, 512, col, hFontBig, g_banner, 2, 0);
}

static void set_banner(const wchar_t *s) {
    wcscpy(g_banner, s);
    g_bannerStart = GetTickCount();
}

static void render_impl(HDC dc) {
    fill_rect_color(dc, 0, 0, WIN_W, WIN_H, CLR_BG);
    draw_grid(dc);
    draw_stairs(dc);
    draw_items(dc);
    draw_monsters(dc);
    draw_hero(dc);
    draw_float_texts(dc);

    rect_color(dc, GRID_OX, GRID_OY, GRID_OX + GRID_PX, GRID_OY + GRID_PY, CLR_GRID_ALT, CLR_BORDER);

    draw_hud(dc);
    draw_banner(dc);

    if (g_game.hero.floor == 1 && g_game.game_over == 0) {
        draw_text(dc, WIN_W / 2, 522, CLR_TEXT_DIM, hFontSmall,
                  L"روی قهرمان بکشید و رها کنید تا پرتاب شود  •  جهتنما: حرکت  •  R: شروع دوباره", 2, 1);
    }

    if (g_game.game_over != 0) {
        fill_rect_color(dc, 0, 0, WIN_W, WIN_H, RGB(0, 0, 0));
        fill_rect_color(dc, 60, 170, WIN_W - 60, 400, RGB(5, 8, 14));
        rect_color(dc, 60, 170, WIN_W - 60, 400, RGB(5, 8, 14), CLR_BORDER);
        wchar_t tmp[64], fa[64];
        if (g_game.game_over == 1) {
            draw_text(dc, WIN_W / 2, 200, CLR_BANNER, hFontTitle, L"پیروز شدی!", 2, 0);
            draw_text(dc, WIN_W / 2, 250, CLR_TEXT, hFont, L"تو هر پنج طبقهی دونجون را پاکسازی کردی.", 2, 0);
        } else {
            draw_text(dc, WIN_W / 2, 200, CLR_HPBAR, hFontTitle, L"شکست خوردی…", 2, 0);
        }
        swprintf(tmp, 64, L"طبقهی %d — سکه %d", g_game.hero.floor, g_game.hero.gold);
        fa_digits(tmp, fa, 64);
        draw_text(dc, WIN_W / 2, 290, CLR_GOLD, hFont, fa, 2, 0);
        draw_text(dc, WIN_W / 2, 340, CLR_TEXT_DIM, hFontSmall, L"برای شروع دوباره کلید R را بزنید", 2, 0);
    }
}

static void render_safe(HDC dc) {
    __try {
        render_impl(dc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_render_error = 1;
        logmsg(L"render fault code=0x%08X - switching to safe rendering",
               (unsigned int)GetExceptionCode());
        fill_rect_color(dc, 0, 0, WIN_W, WIN_H, CLR_BG);
        draw_grid(dc);
        draw_stairs(dc);
        draw_items(dc);
        draw_monsters(dc);
        draw_hero(dc);
        rect_color(dc, GRID_OX, GRID_OY, GRID_OX + GRID_PX, GRID_OY + GRID_PY, CLR_GRID_ALT, CLR_BORDER);
    }
}

/* ---------------- input / actions ---------------- */

static void do_flick(int dx, int dy) {
    if (g_game.game_over != 0) return;
    hero_px(&g_animFromX, &g_animFromY);
    g_animStart = GetTickCount();
    g_animActive = 1;
    game_flick(&g_game, dx, dy);
    if (g_game.stairs_unlocked) set_banner(L"پلهها باز شد! به پلهها برو!");
    if (g_game.game_over == 1) set_banner(L"پیروزی!");
    if (g_game.game_over == -1) set_banner(L"شکست…");
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE);
}

static void do_step(int dx, int dy) {
    if (g_game.game_over != 0) return;
    hero_px(&g_animFromX, &g_animFromY);
    g_animStart = GetTickCount();
    g_animActive = 1;
    game_step(&g_game, dx, dy);
    if (g_game.stairs_unlocked) set_banner(L"پلهها باز شد! به پلهها برو!");
    if (g_game.game_over == 1) set_banner(L"پیروزی!");
    if (g_game.game_over == -1) set_banner(L"شکست…");
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE);
}

/* ---------------- window ---------------- */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;   /* we fully paint; avoid flicker */
    case WM_TIMER:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT cr; GetClientRect(hwnd, &cr);
        render_safe(g_bufDC);
        BitBlt(dc, 0, 0, cr.right, cr.bottom, g_bufDC, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        g_dragX = GET_X_LPARAM(lParam);
        g_dragY = GET_Y_LPARAM(lParam);
        SetCapture(hwnd);
        return 0;
    }
    case WM_LBUTTONUP: {
        ReleaseCapture();
        int ux = GET_X_LPARAM(lParam), uy = GET_Y_LPARAM(lParam);
        int dx = ux - g_dragX, dy = uy - g_dragY;
        int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
        if (adx < 14 && ady < 14) return 0;      /* tap */
        int fx = 0, fy = 0;
        if (adx > ady) { fx = dx > 0 ? 1 : -1; }
        else           { fy = dy > 0 ? 1 : -1; }
        do_flick(fx, fy);
        return 0;
    }
    case WM_KEYDOWN:
        switch (wParam) {
            case VK_UP:   case 0x57: do_step(0, -1); return 0;   /* W */
            case VK_DOWN: case 0x53: do_step(0, 1); return 0;    /* S */
            case VK_LEFT: case 0x41: do_step(-1, 0); return 0;   /* A */
            case VK_RIGHT: case 0x44: do_step(1, 0); return 0;   /* D */
            case 'R':
                game_init(&g_game, 2026);
                set_banner(L"شروع تازه! همهی هیولاها را نابود کن.");
                RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE);
                return 0;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd;
    SetUnhandledExceptionFilter(crash_handler);
    SetProcessDPIAware();

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"DungeonFlickerFaClass";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);

    game_init(&g_game, 2026);
    set_banner(L"همهی هیولاها را نابود کن!");
    logmsg(L"startup ok");

    hFontTitle = CreateFontW(-30, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontBig = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFont = CreateFontW(-17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontSmall = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    if (!hFontTitle) hFontTitle = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!hFontBig)   hFontBig   = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!hFont)      hFont      = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!hFontSmall) hFontSmall = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    HDC scr = GetDC(NULL);
    g_bufDC = CreateCompatibleDC(scr);
    g_bufBmp = CreateCompatibleBitmap(scr, WIN_W, WIN_H);
    if (g_bufDC && g_bufBmp) g_bufOld = SelectObject(g_bufDC, g_bufBmp);
    ReleaseDC(NULL, scr);
    if (!g_bufDC || !g_bufBmp) {
        logmsg(L"back buffer allocation failed");
        return 1;
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, WIN_W, WIN_H };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    if (sx < 0) sx = 0; if (sy < 0) sy = 0;

    HWND hwnd = CreateWindowW(wc.lpszClassName, L"دونجون فلیکر — افسانهی دونجون",
        style, sx, sy, ww, wh, NULL, NULL, hInst, NULL);
    g_hwnd = hwnd;
    if (!hwnd) { logmsg(L"CreateWindowW failed"); return 1; }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetTimer(hwnd, 1, 33, NULL);
    logmsg(L"window shown");

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_bufOld) SelectObject(g_bufDC, g_bufOld);
    if (g_bufBmp) DeleteObject(g_bufBmp);
    if (g_bufDC) DeleteDC(g_bufDC);
    logmsg(L"exit");
    return (int)msg.wParam;
}
