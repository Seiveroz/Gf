/* Dungeon Flicker (Fa) — Windows front-end (Win32 + GDI + Uniscribe).
 * Persian (RTL) text is rendered through Uniscribe so letters shape and
 * join correctly. The game core lives in game_logic.c. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <usp10.h>
#include <math.h>
#include <stdio.h>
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
#define CLR_WALL_HI  RGB(90, 106, 140)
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

/* ---------------- helpers ---------------- */

/* ASCII digit -> Persian (Arabic-Indic) digit */
static void fa_digits(const wchar_t *src, wchar_t *dst, int max) {
    int i = 0, o = 0;
    while (src[i] && o < max - 1) {
        if (src[i] >= L'0' && src[i] <= L'9') dst[o++] = (wchar_t)(L'۰' + (src[i] - L'0'));
        else dst[o++] = src[i];
        i++;
    }
    dst[o] = 0;
}

static void wprint(wchar_t *buf, const wchar_t *fmt, int val) {
    swprintf(buf, 64, fmt, val);
}

/* Draw RTL Persian text with Uniscribe. align: bit0 right, bit1 center-h, bit2 center-v */
static void draw_text(HDC dc, int x, int y, COLORREF col, HFONT font,
                      const wchar_t *text, int align, int forceRTL) {
    if (!text || !text[0]) return;
    SelectObject(dc, font);
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    SCRIPT_STRING_ANALYSIS ssa;
    DWORD flags = SSA_GLYPHS | SSA_FALLBACK;
    if (forceRTL) flags |= SSA_RTL;
    if (FAILED(ScriptStringAnalyse(dc, text, (int)wcslen(text), 0, -1, flags,
                                   0, NULL, NULL, NULL, NULL, NULL, &ssa)))
        return;
    const SIZE *sz = ScriptString_pSize(ssa);
    int cx = x, cy = y;
    if (align & 1) cx = x - sz->cx;              /* right */
    if (align & 2) cx = x - sz->cx / 2;          /* center-h */
    if (align & 4) cy = y - sz->cy / 2;          /* center-v */
    RECT rc = { 0, 0, WIN_W, WIN_H };
    ScriptStringOut(ssa, cx, cy, ETO_CLIPPED, &rc, 0, 0, FALSE);
    ScriptStringFree(ssa);
}

static void add_float(int px, int py, const wchar_t *text) {
    if (g_floatN >= MAX_FLOAT) g_floatN = 0;   /* ring reuse */
    FloatText *f = &g_float[g_floatN++];
    f->x = (float)px; f->y = (float)py; f->start = GetTickCount(); f->active = 1;
    wcscpy(f->text, text);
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

static void draw_rounded(HDC dc, RECT *r, COLORREF fill, int inset, int radius) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN  pe = CreatePen(PS_SOLID, 0, fill);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pe);
    int x = r->left + inset, y = r->top + inset;
    int w = (r->right - r->left) - 2 * inset;
    int h = (r->bottom - r->top) - 2 * inset;
    RoundRect(dc, x, y, x + w, y + h, radius, radius);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pe);
}

static void draw_grid(HDC dc) {
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            RECT r; cell_rect(x, y, &r);
            COLORREF c = ((x + y) % 2) ? CLR_GRID_ALT : CLR_GRID;
            if (g_game.tile[y][x] == TILE_WALL) c = CLR_WALL;
            HBRUSH br = CreateSolidBrush(c);
            FillRect(dc, &r, br);
            DeleteObject(br);
        }
    }
}

static void draw_stairs(HDC dc) {
    int cx = g_game.goal_x, cy = g_game.goal_y;
    RECT r; cell_rect(cx, cy, &r);
    int lx = r.left + 10, rx = r.right - 10;
    int ty = r.top + 10, by = r.bottom - 10;
    if (g_game.stairs_unlocked) {
        HBRUSH b = CreateSolidBrush(CLR_STAIRS);
        HPEN p = CreatePen(PS_SOLID, 2, RGB(200,240,255));
        SelectObject(dc, b); SelectObject(dc, p);
        int n = 4;
        for (int i = 0; i < n; i++) {
            int x0 = lx + (rx - lx) * i / n;
            int x1 = lx + (rx - lx) * (i + 1) / n;
            int y0 = ty + (by - ty) * (n - 1 - i) / n;
            int y1 = ty + (by - ty) * (n - i) / n;
            MoveToEx(dc, x0, y0, NULL); LineTo(dc, x1, y0);
            LineTo(dc, x1, y1); LineTo(dc, x0, y1); LineTo(dc, x0, y0);
        }
        SelectObject(dc, GetStockObject(NULL_PEN));
        HBRUSH bb = CreateSolidBrush(CLR_BORDER);
        SelectObject(dc, bb);
        Rectangle(dc, lx, ty, rx, ty + 6);
        SelectObject(dc, b); SelectObject(dc, p);
        DeleteObject(bb); DeleteObject(b); DeleteObject(p);
    } else {
        /* locked: draw a padlock */
        draw_rounded(dc, &r, RGB(70, 82, 110), 6, 8);
        HBRUSH br = CreateSolidBrush(CLR_BORDER);
        HPEN pe = CreatePen(PS_SOLID, 0, CLR_BORDER);
        SelectObject(dc, br); SelectObject(dc, pe);
        /* shackle */
        HPEN pa = CreatePen(PS_SOLID, 4, CLR_TEXT_DIM);
        SelectObject(dc, pa);
        Arc(dc, lx + 12, ty + 4, rx - 12, ty + 24, lx + 18, ty + 14, rx - 18, ty + 14);
        SelectObject(dc, pa);
        /* body */
        RoundRect(dc, lx + 12, ty + 14, rx - 12, by - 12, 8, 8);
        SelectObject(dc, CreateSolidBrush(CLR_TEXT));
        Ellipse(dc, (lx + rx) / 2 - 3, ty + 20, (lx + rx) / 2 + 3, ty + 27);
        SelectObject(dc, br); SelectObject(dc, pe);
        DeleteObject(pa); DeleteObject(br); DeleteObject(pe);
    }
}

static void draw_items(HDC dc) {
    for (int i = 0; i < g_game.item_count; i++) {
        Item *it = &g_game.items[i];
        if (!it->alive) continue;
        RECT r; cell_rect(it->x, it->y, &r);
        int cx = r.left + TILE / 2, cy = r.top + TILE / 2;
        if (it->type == ITEM_HEAL) {
            HBRUSH b = CreateSolidBrush(CLR_HEAL);
            HPEN p = CreatePen(PS_SOLID, 2, RGB(30, 130, 60));
            SelectObject(dc, b); SelectObject(dc, p);
            Ellipse(dc, cx - 10, cy - 10, cx + 10, cy + 10);
            SelectObject(dc, CreateSolidBrush(RGB(240,255,244)));
            int s = 4, t = 6;
            Rectangle(dc, cx - s, cy - t, cx + s, cy + t);
            Rectangle(dc, cx - t, cy - s, cx + t, cy + s);
            SelectObject(dc, b); SelectObject(dc, p);
            DeleteObject(b); DeleteObject(p);
        } else {
            HBRUSH b = CreateSolidBrush(CLR_GOLD);
            HPEN p = CreatePen(PS_SOLID, 2, RGB(150, 110, 20));
            SelectObject(dc, b); SelectObject(dc, p);
            Ellipse(dc, cx - 10, cy - 10, cx + 10, cy + 10);
            SelectObject(dc, CreateSolidBrush(RGB(120, 85, 10)));
            Ellipse(dc, cx - 6, cy - 6, cx + 6, cy + 6);
            SelectObject(dc, b); SelectObject(dc, p);
            DeleteObject(b); DeleteObject(p);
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
        COLORREF c = monster_color(m->kind);
        HBRUSH b = CreateSolidBrush(c);
        HPEN pe = CreatePen(PS_SOLID, 2, RGB(20, 20, 26));
        SelectObject(dc, b); SelectObject(dc, pe);
        int rad = (m->kind == M_BOSS) ? 17 : (m->kind == M_GOLEM ? 15 : (m->kind == M_SKELETON ? 13 : 11));
        Ellipse(dc, cx - rad, cy - rad, cx + rad, cy + rad);
        /* eyes */
        HBRUSH ew = CreateSolidBrush(RGB(250, 250, 250));
        HBRUSH er = CreateSolidBrush(m->kind == M_BOSS ? RGB(255, 200, 30) : RGB(30, 30, 30));
        SelectObject(dc, ew);
        Ellipse(dc, cx - rad / 2 - 3, cy - 4, cx - rad / 2 + 3, cy + 4);
        Ellipse(dc, cx + rad / 2 - 3, cy - 4, cx + rad / 2 + 3, cy + 4);
        SelectObject(dc, er);
        Ellipse(dc, cx - rad / 2 - 2, cy - 3, cx - rad / 2 + 2, cy + 1);
        Ellipse(dc, cx + rad / 2 - 2, cy - 3, cx + rad / 2 + 2, cy + 1);
        SelectObject(dc, b); SelectObject(dc, pe);
        DeleteObject(ew); DeleteObject(er); DeleteObject(b); DeleteObject(pe);
        /* hp micro-bar */
        float f = (float)m->hp / (float)m->maxhp;
        if (f < 0) f = 0;
        int bw = 30;
        HPEN hp = CreatePen(PS_SOLID, 0, RGB(0,0,0));
        SelectObject(dc, hp);
        HBRUSH hb = CreateSolidBrush(RGB(40,40,40));
        SelectObject(dc, hb);
        Rectangle(dc, cx - bw / 2 - 1, r.top + 3, cx + bw / 2 + 1, r.top + 8);
        HBRUSH hf = CreateSolidBrush(CLR_HPBAR_OK);
        SelectObject(dc, hf);
        Rectangle(dc, cx - bw / 2, r.top + 4, cx - bw / 2 + (int)(bw * f), r.top + 7);
        SelectObject(dc, hp);
        DeleteObject(hp); DeleteObject(hb); DeleteObject(hf);
    }
}

static void draw_hero(HDC dc) {
    int px, py; hero_px(&px, &py);
    /* slide animation interpolation */
    if (g_animActive) {
        DWORD now = GetTickCount();
        DWORD dt = now - g_animStart;
        float t = dt / (float)ANIM_MS;
        if (t > 1) t = 1;
        /* ease-out */
        t = 1 - (1 - t) * (1 - t);
        px = g_animFromX + (int)((px - g_animFromX) * t);
        py = g_animFromY + (int)((py - g_animFromY) * t);
        if (dt >= ANIM_MS) g_animActive = 0;
    }
    /* glow */
    HBRUSH glow = CreateSolidBrush(RGB(40, 90, 140));
    SelectObject(dc, glow);
    Ellipse(dc, px - 16, py - 16, px + 16, py + 16);
    HBRUSH b = CreateSolidBrush(CLR_HERO);
    HPEN pe = CreatePen(PS_SOLID, 2, CLR_HERO_DK);
    SelectObject(dc, b); SelectObject(dc, pe);
    Ellipse(dc, px - 12, py - 12, px + 12, py + 12);
    /* sword (small triangle + handle) */
    HPEN wp = CreatePen(PS_SOLID, 2, RGB(240, 250, 255));
    SelectObject(dc, wp);
    MoveToEx(dc, px + 6, py - 9, NULL);
    LineTo(dc, px + 12, py - 15);
    LineTo(dc, px + 9, py - 6);
    LineTo(dc, px + 6, py - 9);
    SelectObject(dc, pe); SelectObject(dc, b);
    DeleteObject(wp); DeleteObject(b); DeleteObject(pe); DeleteObject(glow);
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
        int alpha = (int)(255 * (1 - t));
        if (alpha < 40) alpha = 40;
        COLORREF col = RGB((t > 0.5 ? 80 : 255), 255, (t > 0.5 ? 80 : 120));
        draw_text(dc, (int)f->x, y, col, hFontSmall, f->text, 2 /*center-h*/, 0);
    }
}

static void draw_hud(HDC dc) {
    /* panel */
    HBRUSH pan = CreateSolidBrush(CLR_PANEL);
    HPEN pe = CreatePen(PS_SOLID, 1, CLR_BORDER);
    SelectObject(dc, pan); SelectObject(dc, pe);
    Rectangle(dc, 8, 8, WIN_W - 8, 74);
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, pan);
    DeleteObject(pan); DeleteObject(pe);

    wchar_t tmp[64], fa[64];
    /* HP */
    draw_text(dc, 24, 20, CLR_TEXT_DIM, hFontSmall, L"جان:", 0, 1);
    int hpw = 180;
    int hx = 24, hy = 40;
    HPEN bpe = CreatePen(PS_SOLID, 0, RGB(0,0,0));
    SelectObject(dc, bpe);
    HBRUSH hbg = CreateSolidBrush(RGB(60, 30, 30));
    SelectObject(dc, hbg);
    Rectangle(dc, hx - 1, hy - 1, hx + hpw + 1, hy + 14);
    float f = (float)g_game.hero.hp / (float)g_game.hero.maxhp;
    if (f < 0) f = 0;
    COLORREF hc = f > 0.4f ? CLR_HPBAR_OK : CLR_HPBAR;
    HBRUSH hf = CreateSolidBrush(hc);
    SelectObject(dc, hf);
    Rectangle(dc, hx, hy, hx + (int)(hpw * f), hy + 12);
    SelectObject(dc, bpe); SelectObject(dc, pan);
    DeleteObject(bpe); DeleteObject(hbg); DeleteObject(hf);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.hp, g_game.hero.maxhp);
    fa_digits(tmp, fa, 64);
    draw_text(dc, hx + hpw / 2, hy + 6, CLR_TEXT, hFontSmall, fa, 6 /*center-h+center-v*/, 0);

    /* floor */
    draw_text(dc, WIN_W / 2, 18, CLR_TEXT_DIM, hFontSmall, L"طبقه", 2, 1);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.floor, MAX_FLOOR);
    fa_digits(tmp, fa, 64);
    draw_text(dc, WIN_W / 2, 42, CLR_TEXT, hFont, fa, 2, 1);

    /* gold */
    draw_text(dc, WIN_W - 24, 20, CLR_TEXT_DIM, hFontSmall, L"سکه", 1, 1);
    swprintf(tmp, 64, L"%d", g_game.hero.gold);
    fa_digits(tmp, fa, 64);
    draw_text(dc, WIN_W - 24, 42, CLR_GOLD, hFont, fa, 1, 1);

    /* attack hint on right edge of panel */
    draw_text(dc, 120, 20, CLR_TEXT_DIM, hFontSmall, L"حمله", 0, 1);
    swprintf(tmp, 64, L"%d", g_game.hero.atk);
    fa_digits(tmp, fa, 64);
    draw_text(dc, 158, 42, CLR_TEXT, hFontSmall, fa, 1, 1);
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

static void render(HDC dc) {
    /* background */
    HBRUSH bg = CreateSolidBrush(CLR_BG);
    FillRect(dc, &(RECT){ 0, 0, WIN_W, WIN_H }, bg);
    DeleteObject(bg);

    draw_grid(dc);
    draw_stairs(dc);
    draw_items(dc);
    draw_monsters(dc);
    draw_hero(dc);
    draw_float_texts(dc);

    /* grid border */
    HPEN pe = CreatePen(PS_SOLID, 3, CLR_BORDER);
    SelectObject(dc, pe);
    Rectangle(dc, GRID_OX, GRID_OY, GRID_OX + GRID_PX, GRID_OY + GRID_PY);
    SelectObject(dc, GetStockObject(NULL_PEN));
    DeleteObject(pe);

    draw_hud(dc);
    draw_banner(dc);

    /* tutorial on floor 1 */
    if (g_game.hero.floor == 1 && g_game.game_over == 0) {
        draw_text(dc, WIN_W / 2, 522, CLR_TEXT_DIM, hFontSmall,
                  L"روی قهرمان بکشید و رها کنید تا پرتاب شود  •  جهتنما: حرکت تکخانهای  •  R: شروع دوباره", 2, 1);
    }

    /* overlays */
    if (g_game.game_over != 0) {
        HBRUSH ov = CreateSolidBrush(RGB(0, 0, 0));
        HBRUSH dark = CreateSolidBrush(RGB(5, 8, 14));
        RECT full = { 0, 0, WIN_W, WIN_H };
        FillRect(dc, &full, ov);
        RECT box = { 60, 170, WIN_W - 60, 400 };
        FillRect(dc, &box, dark);
        HPEN bpe = CreatePen(PS_SOLID, 3, CLR_BORDER);
        SelectObject(dc, bpe);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, box.left, box.top, box.right, box.bottom);
        SelectObject(dc, GetStockObject(NULL_PEN));
        DeleteObject(bpe);
        DeleteObject(ov); DeleteObject(dark);

        wchar_t tmp[64], fa[64];
        if (g_game.game_over == 1) {
            draw_text(dc, WIN_W / 2, 200, CLR_BANNER, hFontTitle, L"پیروز شدی!", 2, 0);
            draw_text(dc, WIN_W / 2, 250, CLR_TEXT, hFont, L"تو هر پنج طبقهی دونجون را پاکسازی کردی.", 2, 0);
        } else {
            draw_text(dc, WIN_W / 2, 200, CLR_HPBAR, hFontTitle, L"شکست خوردی…", 2, 0);
        }
        swprintf(tmp, 64, L"طبقهی %d  —  سکه %d", g_game.hero.floor, g_game.hero.gold);
        fa_digits(tmp, fa, 64);
        draw_text(dc, WIN_W / 2, 290, CLR_GOLD, hFont, fa, 2, 0);
        draw_text(dc, WIN_W / 2, 340, CLR_TEXT_DIM, hFontSmall, L"برای شروع دوباره کلید R را بزنید", 2, 0);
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
static HWND g_hwnd;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        return 0;
    case WM_TIMER:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT cr; GetClientRect(hwnd, &cr);
        render(g_bufDC);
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
            case VK_UP: case 0x57: do_step(0, -1); return 0;   /* W */
            case VK_DOWN: case 0x53: do_step(0, 1); return 0;  /* S */
            case VK_LEFT: case 0x41: do_step(-1, 0); return 0; /* A */
            case VK_RIGHT: case 0x44: do_step(1, 0); return 0; /* D */
            case 'R': game_init(&g_game, 2026); set_banner(L"شروع تازه! همهی هیولاها را نابود کن."); RedrawWindow(hwnd,NULL,NULL,RDW_INVALIDATE); return 0;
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
    (void)hPrev; (void)lpCmd; (void)nShow;
    SetProcessDPIAware();

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"DungeonFlickerFaClass";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);

    game_init(&g_game, 2026);
    set_banner(L"همهی هیولاها را نابود کن!");

    hFontTitle = CreateFontW(-30, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontBig = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFont = CreateFontW(-17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontSmall = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    /* back buffer */
    HDC scr = GetDC(NULL);
    g_bufDC = CreateCompatibleDC(scr);
    g_bufBmp = CreateCompatibleBitmap(scr, WIN_W, WIN_H);
    g_bufOld = SelectObject(g_bufDC, g_bufBmp);
    ReleaseDC(NULL, scr);

    /* compute outer window size so the CLIENT area is exactly WIN_W x WIN_H */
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
    if (!hwnd) return 1;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetTimer(hwnd, 1, 33, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    SelectObject(g_bufDC, g_bufOld);
    DeleteObject(g_bufBmp);
    DeleteDC(g_bufDC);
    return (int)msg.wParam;
}
