/* Dungeon Flicker (Fa) — Windows front-end (Win32 + GDI + Uniscribe).
 * Persian (RTL) text rendered through Uniscribe so letters shape and join.
 * Embedded audio (SFX + music loop) played via PlaySound.
 * Robustness: every paint is wrapped in SEH so a graphics fault never kills
 * the game; any fault is logged to %TEMP%\DungeonFlicker.log and rendering
 * falls back to safe GDI text. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <usp10.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "game_logic.h"
#include "audio_data.h"

static HWND g_hwnd;
static int  g_dragX, g_dragY;

/* ---------------- layout ---------------- */
#define TILE      48
#define WIN_W     680
#define WIN_H     600
#define GRID_OX   100
#define GRID_OY   96
#define GRID_PX   (GRID_W*TILE)     /* 480 */
#define GRID_PY   (GRID_H*TILE)     /* 384 */

/* ---------------- colors ---------------- */
#define CLR_BG_TOP   RGB(26, 32, 48)
#define CLR_BG_BOT   RGB(10, 13, 20)
#define CLR_PANEL    RGB(24, 30, 44)
#define CLR_PANEL_HI RGB(34, 42, 60)
#define CLR_GRID     RGB(38, 46, 64)
#define CLR_GRID_ALT RGB(43, 52, 72)
#define CLR_BORDER   RGB(96, 112, 146)
#define CLR_WALL     RGB(58, 70, 96)
#define CLR_WALL_HI  RGB(82, 98, 132)
#define CLR_HERO     RGB(74, 174, 255)
#define CLR_HERO_DK  RGB(26, 92, 168)
#define CLR_RAT      RGB(156, 122, 96)
#define CLR_SKEL     RGB(214, 214, 208)
#define CLR_GOLEM    RGB(126, 96, 74)
#define CLR_BOSS     RGB(206, 62, 62)
#define CLR_HEAL     RGB(74, 224, 114)
#define CLR_GOLD     RGB(255, 208, 72)
#define CLR_HPBAR    RGB(230, 80, 80)
#define CLR_HPBAR_OK RGB(92, 214, 112)
#define CLR_TEXT     RGB(238, 243, 252)
#define CLR_TEXT_DIM RGB(158, 170, 192)
#define CLR_STAIRS   RGB(124, 204, 255)
#define CLR_BANNER   RGB(255, 214, 90)

static Game g_game;
static HFONT hFontTitle, hFontBig, hFont, hFontSmall;
static HDC  g_bufDC;
static HBITMAP g_bufBmp, g_bufOld;

static int g_render_error = 0;

/* ---------------- ui state ---------------- */
static int g_phase = 0;   /* 0=intro 1=playing 2=paused */
static int g_introBtnX, g_introBtnY, g_introBtnW, g_introBtnH;

/* ---------------- animation / fx state ---------------- */
typedef struct { float x, y, vx, vy; int life, max; int kind; } Particle;
#define MAX_PARTICLES 96
static Particle g_parts[MAX_PARTICLES];
static int g_partsN = 0;

typedef struct { float x, y; DWORD start; int active; int heal; wchar_t text[32]; } FloatText;
#define MAX_FLOAT 24
static FloatText g_float[MAX_FLOAT];
static int g_floatN = 0;

static int g_animFromX, g_animFromY, g_animActive = 0;
static DWORD g_animStart = 0;
#define ANIM_MS 140

static int g_attackAnim = 0;      /* hero sword swing timer */
static DWORD g_attackStart = 0;
#define ATTACK_MS 220

static int g_heroBounce = 0;      /* gentle idle bobbing */
static DWORD g_bounceAcc = 0;

static wchar_t g_banner[96];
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
        DWORD wr; wchar_t line[600];
        wsprintfW(line, L"[%lu] %s\r\n", (unsigned long)GetTickCount(), buf);
        WriteFile(f, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &wr, NULL);
        CloseHandle(f);
    }
}

static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
    logmsg(L"UNHANDLED EXCEPTION code=0x%08X at 0x%p",
           (unsigned int)ep->ExceptionRecord->ExceptionCode,
           ep->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---------------- audio ---------------- */
static AudioClip *clip(const char *name) {
    for (int i = 0; i < AUDIO_CLIP_COUNT; i++)
        if (strcmp(g_audio[i].name, name) == 0) return (AudioClip *)&g_audio[i];
    return NULL;
}
static void play_sfx(const char *name, BOOL loop) {
    AudioClip *c = clip(name);
    if (!c) return;
    PlaySoundW((LPCWSTR)c->data, NULL,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT | (loop ? SND_LOOP : 0));
}
static void stop_audio(void) { PlaySoundW(NULL, 0, 0); }

static void start_bgm(void) {
    AudioClip *c = clip("music");
    if (c) PlaySoundW((LPCWSTR)c->data, NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | SND_LOOP);
}

/* ---------------- helpers ---------------- */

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
    HPEN   pe = CreatePen(PS_SOLID, 2, pen);
    if (!br || !pe) { if (br) DeleteObject(br); if (pe) DeleteObject(pe); return; }
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pe);
    Rectangle(dc, l, t, r, b);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pe);
}
static void line_color(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int width) {
    HPEN p = CreatePen(PS_SOLID, width, c);
    if (!p) return;
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, x1, y1, NULL); LineTo(dc, x2, y2);
    SelectObject(dc, op); DeleteObject(p);
}

static void draw_text(HDC dc, int x, int y, COLORREF col, HFONT font,
                      const wchar_t *text, int align, int forceRTL) {
    if (!text || !text[0]) return;
    if (!font) font = hFont;
    HFONT old = SelectObject(dc, font);
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    if (g_render_error) {
        RECT rc = { 0, 0, WIN_W, WIN_H };
        UINT fl = DT_NOPREFIX | DT_SINGLELINE;
        if (forceRTL) fl |= DT_RTLREADING;
        if (align & 1) fl |= DT_RIGHT; else if (align & 2) fl |= DT_CENTER;
        if (align & 4) fl |= DT_VCENTER;
        DrawTextW(dc, text, -1, &rc, fl);
        SelectObject(dc, old);
        return;
    }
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
        RECT rc = { 0, 0, WIN_W, WIN_H };
        UINT fl = DT_NOPREFIX | DT_SINGLELINE;
        if (forceRTL) fl |= DT_RTLREADING;
        if (align & 1) fl |= DT_RIGHT; else if (align & 2) fl |= DT_CENTER;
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

/* ---------------- particles / floaters ---------------- */
static void spawn_particles(int px, int py, int kind, int count) {
    static const float dir[][2] = { {1,0},{1,-1},{0,-1},{-1,-1},{-1,0},{-1,1},{0,1},{1,1} };
    for (int i = 0; i < count && g_partsN < MAX_PARTICLES; i++) {
        Particle *p = &g_parts[g_partsN++];
        p->x = px; p->y = py;
        int d = (i + g_partsN) % 8;
        float spd = (kind == 0) ? 90 + (i % 4) * 30 : 40 + (i % 3) * 20;
        p->vx = dir[d][0] * spd; p->vy = dir[d][1] * spd;
        p->life = p->max = (kind == 0) ? 300 + (i % 3) * 80 : 500;
        p->kind = kind;
    }
}
static void add_float(int px, int py, const wchar_t *text, int heal) {
    if (g_floatN >= MAX_FLOAT) g_floatN = 0;
    FloatText *f = &g_float[g_floatN++];
    f->x = px; f->y = py; f->start = GetTickCount(); f->active = 1; f->heal = heal;
    wcscpy(f->text, text);
}

/* ---------------- rendering: background ---------------- */
static void draw_background(HDC dc) {
    /* vertical gradient */
    for (int y = 0; y < WIN_H; y += 2) {
        float t = (float)y / WIN_H;
        int r = (int)(26 + (10 - 26) * t);
        int g = (int)(32 + (13 - 32) * t);
        int b = (int)(48 + (20 - 48) * t);
        fill_rect_color(dc, 0, y, WIN_W, y + 2, RGB(r, g, b));
    }
}

static void draw_grid(HDC dc) {
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            RECT r; cell_rect(x, y, &r);
            if (g_game.tile[y][x] == TILE_WALL) {
                fill_rect_color(dc, r.left, r.top, r.right, r.bottom, CLR_WALL);
                /* brick highlights */
                fill_rect_color(dc, r.left, r.top, r.right, r.top + 3, CLR_WALL_HI);
                fill_rect_color(dc, r.left, r.top, r.left + 3, r.bottom, CLR_WALL_HI);
            } else {
                COLORREF c = ((x + y) % 2) ? CLR_GRID_ALT : CLR_GRID;
                fill_rect_color(dc, r.left, r.top, r.right, r.bottom, c);
                /* subtle inner shadow */
                fill_rect_color(dc, r.left, r.top, r.right, r.top + 1, RGB(52, 62, 84));
            }
        }
    }
}

static void draw_stairs(HDC dc) {
    int cx = g_game.goal_x, cy = g_game.goal_y;
    RECT r; cell_rect(cx, cy, &r);
    int lx = r.left + 8, rx = r.right - 8, ty = r.top + 8, by = r.bottom - 8;
    if (g_game.stairs_unlocked) {
        int n = 4;
        for (int i = 0; i < n; i++) {
            int x0 = lx + (rx - lx) * i / n;
            int x1 = lx + (rx - lx) * (i + 1) / n;
            int y0 = ty + (by - ty) * (n - 1 - i) / n;
            int y1 = ty + (by - ty) * (n - i) / n;
            fill_rect_color(dc, x0, y0, x1, y1, CLR_STAIRS);
            fill_rect_color(dc, x0, y0, x1, y0 + 2, RGB(200, 240, 255));
        }
    } else {
        fill_rect_color(dc, lx, ty, rx, by, RGB(58, 70, 96));
        HPEN pe = CreatePen(PS_SOLID, 4, CLR_TEXT_DIM);
        if (pe) {
            HGDIOBJ op = SelectObject(dc, pe);
            Arc(dc, lx + 8, ty + 2, rx - 8, ty + 18, lx + 12, ty + 10, rx - 12, ty + 10);
            SelectObject(dc, op); DeleteObject(pe);
        }
        fill_rect_color(dc, lx + 4, ty + 9, rx - 4, by - 5, CLR_BORDER);
        fill_rect_color(dc, (lx + rx) / 2 - 3, ty + 15, (lx + rx) / 2 + 3, ty + 22, CLR_TEXT);
    }
}

static void draw_items(HDC dc) {
    for (int i = 0; i < g_game.item_count; i++) {
        Item *it = &g_game.items[i];
        if (!it->alive) continue;
        RECT r; cell_rect(it->x, it->y, &r);
        int cx = r.left + TILE / 2, cy = r.top + TILE / 2;
        /* soft glow */
        ellipse_color(dc, cx - 14, cy - 14, cx + 14, cy + 14, RGB(0,0,0), RGB(0,0,0));
        if (it->type == ITEM_HEAL) {
            ellipse_color(dc, cx - 10, cy - 10, cx + 10, cy + 10, CLR_HEAL, RGB(28, 130, 58));
            fill_rect_color(dc, cx - 4, cy - 6, cx + 4, cy + 6, RGB(244, 255, 246));
            fill_rect_color(dc, cx - 6, cy - 4, cx + 6, cy + 4, RGB(244, 255, 246));
        } else {
            ellipse_color(dc, cx - 11, cy - 11, cx + 11, cy + 11, CLR_GOLD, RGB(150, 108, 18));
            ellipse_color(dc, cx - 6, cy - 6, cx + 6, cy + 6, RGB(120, 85, 10), RGB(120, 85, 10));
            /* sparkle */
            DWORD t = GetTickCount();
            if (((t / 400) % 4) == (i % 4)) {
                line_color(dc, cx, cy - 9, cx, cy - 4, RGB(255, 240, 200), 2);
                line_color(dc, cx, cy + 4, cx, cy + 9, RGB(255, 240, 200), 2);
            }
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

static void draw_monster_sprite(HDC dc, int cx, int cy, Monster *m) {
    int rad = (m->kind == M_BOSS) ? 17 : (m->kind == M_GOLEM ? 15 : (m->kind == M_SKELETON ? 13 : 11));
    COLORREF c = monster_color(m->kind);
    /* shadow */
    ellipse_color(dc, cx - rad, cy + rad - 2, cx + rad, cy + rad + 3, RGB(0, 0, 0), RGB(0, 0, 0));
    if (m->kind == M_RAT) {
        /* ears */
        ellipse_color(dc, cx - rad - 3, cy - rad - 2, cx - 2, cy - rad + 6, c, RGB(20,20,26));
        ellipse_color(dc, cx + 2, cy - rad - 2, cx + rad + 3, cy - rad + 6, c, RGB(20,20,26));
        ellipse_color(dc, cx - rad, cy - rad, cx + rad, cy + rad, c, RGB(20, 20, 26));
        ellipse_color(dc, cx - rad/2 - 2, cy - 4, cx - rad/2 + 2, cy + 2, RGB(20,20,20), RGB(20,20,20));
        ellipse_color(dc, cx + rad/2 - 2, cy - 4, cx + rad/2 + 2, cy + 2, RGB(20,20,20), RGB(20,20,20));
        /* tail */
        line_color(dc, cx + rad - 4, cy + rad - 4, cx + rad + 8, cy + rad - 8, c, 3);
    } else if (m->kind == M_SKELETON) {
        ellipse_color(dc, cx - rad, cy - rad, cx + rad, cy + rad, c, RGB(70,70,70));
        ellipse_color(dc, cx - rad/2 - 3, cy - 4, cx - rad/2 + 2, cy + 3, RGB(30,30,30), RGB(30,30,30));
        ellipse_color(dc, cx + rad/2 - 2, cy - 4, cx + rad/2 + 3, cy + 3, RGB(30,30,30), RGB(30,30,30));
        line_color(dc, cx - rad/2 - 1, cy + 5, cx + rad/2 + 1, cy + 5, RGB(40,40,40), 1);
        line_color(dc, cx - rad/2 - 1, cy + 7, cx + rad/2 + 1, cy + 7, RGB(40,40,40), 1);
    } else if (m->kind == M_GOLEM) {
        ellipse_color(dc, cx - rad, cy - rad, cx + rad, cy + rad, c, RGB(40,28,20));
        line_color(dc, cx - 8, cy - 6, cx + 6, cy + 2, RGB(70, 50, 36), 2);
        line_color(dc, cx + 4, cy - 12, cx + 8, cy - 2, RGB(70, 50, 36), 2);
        ellipse_color(dc, cx - rad/2 - 2, cy - 4, cx - rad/2 + 2, cy + 2, RGB(60,20,20), RGB(60,20,20));
        ellipse_color(dc, cx + rad/2 - 2, cy - 4, cx + rad/2 + 2, cy + 2, RGB(60,20,20), RGB(60,20,20));
    } else { /* boss */
        ellipse_color(dc, cx - rad, cy - rad, cx + rad, cy + rad, c, RGB(60, 10, 10));
        /* horns */
        line_color(dc, cx - 10, cy - 14, cx - 16, cy - 24, RGB(220, 210, 200), 4);
        line_color(dc, cx + 10, cy - 14, cx + 16, cy - 24, RGB(220, 210, 200), 4);
        ellipse_color(dc, cx - rad/2 - 3, cy - 4, cx - rad/2 + 2, cy + 3, RGB(255, 200, 30), RGB(255, 200, 30));
        ellipse_color(dc, cx + rad/2 - 2, cy - 4, cx + rad/2 + 3, cy + 3, RGB(255, 200, 30), RGB(255, 200, 30));
        line_color(dc, cx - 8, cy + 8, cx + 8, cy + 8, RGB(255,255,255), 2);
    }
    /* hp micro-bar */
    float f = (float)m->hp / (float)m->maxhp;
    if (f < 0) f = 0; if (f > 1) f = 1;
    int bw = 30;
    RECT r; cell_rect(m->x, m->y, &r);
    fill_rect_color(dc, cx - bw/2 - 1, r.top + 3, cx + bw/2 + 1, r.top + 8, RGB(40,40,40));
    COLORREF hc = f > 0.4f ? CLR_HPBAR_OK : CLR_HPBAR;
    fill_rect_color(dc, cx - bw/2, r.top + 4, cx - bw/2 + (int)(bw*f), r.top + 7, hc);
}

static void draw_monsters(HDC dc) {
    for (int i = 0; i < g_game.monster_count; i++) {
        Monster *m = &g_game.monsters[i];
        if (!m->alive) continue;
        RECT r; cell_rect(m->x, m->y, &r);
        int cx = r.left + TILE / 2, cy = r.top + TILE / 2;
        draw_monster_sprite(dc, cx, cy, m);
    }
}

static void draw_hero(HDC dc) {
    int px, py; hero_px(&px, &py);
    DWORD now = GetTickCount();
    if (g_animActive) {
        DWORD dt = now - g_animStart;
        float t = dt / (float)ANIM_MS;
        if (t > 1) t = 1;
        t = 1 - (1 - t) * (1 - t);
        px = g_animFromX + (int)((px - g_animFromX) * t);
        py = g_animFromY + (int)((py - g_animFromY) * t);
        if (dt >= ANIM_MS) g_animActive = 0;
    }
    /* idle bob */
    int bob = (int)(3 * sin(now / 220.0));
    py += bob;
    /* shadow */
    ellipse_color(dc, px - 14, py + 12, px + 14, py + 17, RGB(0,0,0), RGB(0,0,0));
    /* glow */
    ellipse_color(dc, px - 17, py - 17, px + 17, py + 17, RGB(40, 92, 140), RGB(40,92,140));
    /* body */
    ellipse_color(dc, px - 12, py - 12, px + 12, py + 12, CLR_HERO, CLR_HERO_DK);
    /* helmet dome */
    HBRUSH b = CreateSolidBrush(RGB(90, 190, 255));
    if (b) {
        SelectObject(dc, b);
        Pie(dc, px - 9, py - 11, px + 9, py + 2, px + 9, py - 4, px - 9, py - 4);
        DeleteObject(b);
    }
    /* visor slit */
    line_color(dc, px - 5, py - 1, px + 5, py - 1, RGB(12, 60, 110), 2);
    /* face */
    ellipse_color(dc, px - 3, py + 1, px - 1, py + 3, RGB(12, 60, 110), RGB(12,60,110));
    ellipse_color(dc, px + 1, py + 1, px + 3, py + 3, RGB(12, 60, 110), RGB(12,60,110));
    /* sword swing */
    if (g_attackAnim) {
        DWORD dt = now - g_attackStart;
        if (dt >= ATTACK_MS) g_attackAnim = 0;
        else {
            float a = (dt / (float)ATTACK_MS) * 1.6f - 0.8f;
            float sx = px + cos(a) * 14, sy = py - 6 + sin(a) * 14;
            line_color(dc, px + 4, py - 6, (int)sx, (int)sy, RGB(240, 250, 255), 3);
            line_color(dc, (int)sx, (int)sy, (int)(sx + cos(a) * 8), (int)(sy + sin(a) * 8), RGB(255,255,255), 3);
        }
    } else {
        /* resting sword */
        line_color(dc, px + 6, py - 9, px + 13, py - 15, RGB(240, 250, 255), 3);
    }
}

static void draw_particles(HDC dc) {
    DWORD now = GetTickCount();
    for (int i = 0; i < g_partsN; i++) {
        Particle *p = &g_parts[i];
        if (p->life <= 0) continue;
        p->x += p->vx * 0.016f;
        p->y += p->vy * 0.016f;
        p->vy += (p->kind == 0 ? 300.0f : 40.0f) * 0.016f;
        p->life -= 16;
        if (p->life <= 0) continue;
        float t = p->life / (float)p->max;
        int sz = (p->kind == 0) ? 3 : 2;
        COLORREF c = p->kind == 0 ? RGB(255, (int)(180*t + 60), 60) : RGB(255, 220, 120);
        ellipse_color(dc, (int)p->x - sz, (int)p->y - sz, (int)p->x + sz, (int)p->y + sz, c, c);
    }
    (void)now;
}

static void draw_float_texts(HDC dc) {
    DWORD now = GetTickCount();
    for (int i = 0; i < g_floatN; i++) {
        FloatText *f = &g_float[i];
        if (!f->active) continue;
        DWORD age = now - f->start;
        if (age > 900) { f->active = 0; continue; }
        float t = age / 900.0f;
        int y = (int)(f->y - t * 30);
        COLORREF col = f->heal ? CLR_HEAL : RGB(255, (int)(140 * (1 - t) + 255 * t), 90);
        draw_text(dc, (int)f->x, y, col, hFontSmall, f->text, 2, 0);
    }
}

/* ---------------- HUD ---------------- */
static void draw_hud(HDC dc) {
    /* top panel */
    rect_color(dc, 8, 8, WIN_W - 8, 84, CLR_PANEL, CLR_BORDER);
    /* title */
    draw_text(dc, WIN_W / 2, 16, CLR_BANNER, hFontBig, L"دونجون فلیکر", 2, 1);

    wchar_t tmp[64], fa[64];

    /* HP */
    draw_text(dc, 24, 24, CLR_TEXT_DIM, hFontSmall, L"جان", 0, 1);
    int hpw = 200, hx = 24, hy = 46;
    float f = (float)g_game.hero.hp / (float)g_game.hero.maxhp;
    if (f < 0) f = 0; if (f > 1) f = 1;
    COLORREF hc = f > 0.4f ? CLR_HPBAR_OK : CLR_HPBAR;
    fill_rect_color(dc, hx - 1, hy - 1, hx + hpw + 1, hy + 16, RGB(40, 30, 30));
    fill_rect_color(dc, hx, hy, hx + (int)(hpw * f), hy + 14, hc);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.hp, g_game.hero.maxhp);
    fa_digits(tmp, fa, 64);
    draw_text(dc, hx + hpw / 2, hy + 7, CLR_TEXT, hFontSmall, fa, 6, 0);

    /* floor badge */
    int fx = WIN_W - 210;
    draw_text(dc, fx + 60, 24, CLR_TEXT_DIM, hFontSmall, L"طبقه", 2, 1);
    swprintf(tmp, 64, L"%d / %d", g_game.hero.floor, MAX_FLOOR);
    fa_digits(tmp, fa, 64);
    draw_text(dc, fx + 60, 52, CLR_TEXT, hFont, fa, 2, 1);

    /* gold */
    int gx = WIN_W - 130;
    ellipse_color(dc, gx - 10, 40, gx + 10, 60, CLR_GOLD, RGB(150, 108, 18));
    swprintf(tmp, 64, L"%d", g_game.hero.gold);
    fa_digits(tmp, fa, 64);
    draw_text(dc, gx + 18, 50, CLR_GOLD, hFont, fa, 0, 1);

    /* attack */
    int ax = WIN_W - 58;
    draw_text(dc, ax, 24, CLR_TEXT_DIM, hFontSmall, L"حمله", 2, 1);
    swprintf(tmp, 64, L"%d", g_game.hero.atk);
    fa_digits(tmp, fa, 64);
    draw_text(dc, ax, 52, CLR_TEXT, hFont, fa, 2, 1);
}

static void draw_banner(HDC dc) {
    if (!g_banner[0]) return;
    DWORD age = GetTickCount() - g_bannerStart;
    if (age > 5000) { g_banner[0] = 0; return; }
    int fade = (age > 4300) ? (int)(255 * (5000 - age) / 700) : 255;
    if (fade < 0) fade = 0;
    COLORREF col = RGB(255 * fade / 255, 214 * fade / 255, 90 * fade / 255);
    /* banner backdrop */
    int bwidth = 400;
    fill_rect_color(dc, WIN_W/2 - bwidth/2, 496, WIN_W/2 + bwidth/2, 532, RGB(10,13,20));
    rect_color(dc, WIN_W/2 - bwidth/2, 496, WIN_W/2 + bwidth/2, 532, RGB(10,13,20), CLR_BORDER);
    draw_text(dc, WIN_W / 2, 514, col, hFontBig, g_banner, 2, 1);
}

static void set_banner(const wchar_t *s) {
    wcscpy(g_banner, s);
    g_bannerStart = GetTickCount();
}

/* ---------------- screens ---------------- */
static void draw_intro(HDC dc) {
    draw_background(dc);
    /* title */
    draw_text(dc, WIN_W/2, 120, CLR_BANNER, hFontTitle, L"دونجون فلیکر", 2, 1);
    draw_text(dc, WIN_W/2, 180, CLR_TEXT, hFontBig, L"افسانهٔ دونجون", 2, 1);
    draw_text(dc, WIN_W/2, 230, CLR_TEXT_DIM, hFont, L"قهرمان را پرتاب کن و از دونجون جان سالم به در ببر!", 2, 1);

    /* decorative hero + a monster */
    ellipse_color(dc, WIN_W/2 - 60, 300, WIN_W/2 - 20, 340, CLR_HERO, CLR_HERO_DK);
    ellipse_color(dc, WIN_W/2 + 20, 300, WIN_W/2 + 60, 340, CLR_BOSS, RGB(60,10,10));
    line_color(dc, WIN_W/2 - 46, 308, WIN_W/2 - 34, 296, RGB(255,255,255), 3);
    line_color(dc, WIN_W/2 - 6, 306, WIN_W/2 + 6, 306, RGB(255,255,255), 2);

    /* start button */
    g_introBtnW = 220; g_introBtnH = 54;
    g_introBtnX = WIN_W/2 - g_introBtnW/2;
    g_introBtnY = 400;
    fill_rect_color(dc, g_introBtnX, g_introBtnY, g_introBtnX+g_introBtnW, g_introBtnY+g_introBtnH, CLR_HERO);
    rect_color(dc, g_introBtnX, g_introBtnY, g_introBtnX+g_introBtnW, g_introBtnY+g_introBtnH, CLR_HERO, CLR_HERO_DK);
    draw_text(dc, WIN_W/2, g_introBtnY + g_introBtnH/2, RGB(4, 33, 58), hFontBig, L"شروع بازی", 2, 1);

    draw_text(dc, WIN_W/2, 470, CLR_TEXT_DIM, hFontSmall,
              L"کشیدن ماوس یا جهتنما  •  برای شروع روی دکمه کلیک یا Enter را بزن", 2, 1);
    draw_text(dc, WIN_W/2, 560, CLR_TEXT_DIM, hFontSmall, L"نسخهٔ ۱٫۱  —  ساختهشده با Win32 + Uniscribe", 2, 1);
}

static void draw_pause(HDC dc) {
    fill_rect_color(dc, 0, 0, WIN_W, WIN_H, RGB(0,0,0));
    draw_text(dc, WIN_W/2, 250, CLR_BANNER, hFontTitle, L"توقف", 2, 1);
    draw_text(dc, WIN_W/2, 320, CLR_TEXT, hFont, L"برای ادامه کلید P یا Esc را بزنید", 2, 1);
}

static void render_impl(HDC dc) {
    draw_background(dc);
    if (g_phase == 0) { draw_intro(dc); return; }

    draw_grid(dc);
    draw_stairs(dc);
    draw_items(dc);
    draw_monsters(dc);
    draw_hero(dc);
    draw_particles(dc);
    draw_float_texts(dc);

    rect_color(dc, GRID_OX, GRID_OY, GRID_OX + GRID_PX, GRID_OY + GRID_PY, CLR_GRID_ALT, CLR_BORDER);
    draw_hud(dc);
    draw_banner(dc);

    if (g_game.hero.floor == 1 && g_game.game_over == 0) {
        draw_text(dc, WIN_W / 2, 560, CLR_TEXT_DIM, hFontSmall,
                  L"کشیدن ماوس: پرتاب  •  جهتنما: تکحرکت  •  R: شروع دوباره  •  P: توقف", 2, 1);
    }

    if (g_game.game_over != 0) {
        fill_rect_color(dc, 0, 0, WIN_W, WIN_H, RGB(0, 0, 0));
        fill_rect_color(dc, 90, 190, WIN_W - 90, 420, RGB(5, 8, 14));
        rect_color(dc, 90, 190, WIN_W - 90, 420, RGB(5, 8, 14), CLR_BORDER);
        wchar_t tmp[64], fa[64];
        if (g_game.game_over == 1) {
            draw_text(dc, WIN_W / 2, 230, CLR_BANNER, hFontTitle, L"پیروز شدی!", 2, 0);
            draw_text(dc, WIN_W / 2, 285, CLR_TEXT, hFont, L"هر پنج طبقهٔ دونجون را پاکسازی کردی.", 2, 0);
        } else {
            draw_text(dc, WIN_W / 2, 230, CLR_HPBAR, hFontTitle, L"شکست خوردی…", 2, 0);
            draw_text(dc, WIN_W / 2, 285, CLR_TEXT, hFont, L"قهرمان از پا درآمد. دوباره تلاش کن!", 2, 0);
        }
        swprintf(tmp, 64, L"طبقهٔ %d  —  سکه %d", g_game.hero.floor, g_game.hero.gold);
        fa_digits(tmp, fa, 64);
        draw_text(dc, WIN_W / 2, 340, CLR_GOLD, hFont, fa, 2, 0);
        draw_text(dc, WIN_W / 2, 385, CLR_TEXT_DIM, hFontSmall, L"برای شروع دوباره کلید R را بزنید", 2, 0);
    } else if (g_phase == 2) {
        draw_pause(dc);
    }
}

static void render_safe(HDC dc) {
    __try {
        render_impl(dc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_render_error = 1;
        logmsg(L"render fault code=0x%08X - switching to safe rendering",
               (unsigned int)GetExceptionCode());
        fill_rect_color(dc, 0, 0, WIN_W, WIN_H, CLR_BG_BOT);
        draw_grid(dc);
        draw_stairs(dc);
        draw_items(dc);
        draw_monsters(dc);
        draw_hero(dc);
        rect_color(dc, GRID_OX, GRID_OY, GRID_OX + GRID_PX, GRID_OY + GRID_PY, CLR_GRID_ALT, CLR_BORDER);
    }
}

/* ---------------- input / actions ---------------- */

static void start_game(void) {
    g_phase = 1;
    game_init(&g_game, 2026);
    set_banner(L"همهی هیولاها را نابود کن!");
    play_sfx("click", FALSE);
    start_bgm();
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE);
}

/* handle a just-executed move: play combat/collect sounds, particles, banners */
static void after_action(const Game *before) {
    int px, py; hero_px(&px, &py);
    if (g_game.hero.gold > before->hero.gold) {
        play_sfx("coin", FALSE);
        g_attackAnim = 1; g_attackStart = GetTickCount();
        spawn_particles(px, py - 10, 0, 6);
    } else if (g_game.hero.hp < before->hero.hp) {
        play_sfx("hit", FALSE);
        g_attackAnim = 1; g_attackStart = GetTickCount();
        spawn_particles(px, py - 10, 0, 10);
        add_float(px, py - 16, L"ضربه خوردی!", 0);
    } else if (g_game.hero.hp > before->hero.hp) {
        play_sfx("potion", FALSE);
        add_float(px, py - 16, L"+جان", 1);
    }
    if (g_game.stairs_unlocked && !before->stairs_unlocked)
        set_banner(L"پلهها باز شد! به پلهها برو!");
    if (g_game.hero.floor != before->hero.floor)
        set_banner(L"طبقهٔ جدید! به پلهها برو.");
    if (g_game.game_over != 0 && before->game_over == 0) {
        if (g_game.game_over == 1) { play_sfx("victory", FALSE); stop_audio(); set_banner(L"پیروزی!"); }
        else if (g_game.game_over == -1) { play_sfx("defeat", FALSE); stop_audio(); set_banner(L"شکست…"); }
    }
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE);
}

static void do_flick(int dx, int dy) {
    if (g_phase != 1 || g_game.game_over != 0) return;
    Game before = g_game;
    hero_px(&g_animFromX, &g_animFromY);
    g_animStart = GetTickCount();
    g_animActive = 1;
    game_flick(&g_game, dx, dy);
    after_action(&before);
}

static void do_step(int dx, int dy) {
    if (g_phase != 1 || g_game.game_over != 0) return;
    Game before = g_game;
    hero_px(&g_animFromX, &g_animFromY);
    g_animStart = GetTickCount();
    g_animActive = 1;
    game_step(&g_game, dx, dy);
    after_action(&before);
}

/* ---------------- window ---------------- */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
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
        if (g_phase == 0) {
            if (ux >= g_introBtnX && ux <= g_introBtnX + g_introBtnW &&
                uy >= g_introBtnY && uy <= g_introBtnY + g_introBtnH) start_game();
            return 0;
        }
        int dx = ux - g_dragX, dy = uy - g_dragY;
        int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
        if (adx < 14 && ady < 14) return 0;
        int fx = 0, fy = 0;
        if (adx > ady) { fx = dx > 0 ? 1 : -1; } else { fy = dy > 0 ? 1 : -1; }
        do_flick(fx, fy);
        return 0;
    }
    case WM_KEYDOWN:
        switch (wParam) {
            case VK_RETURN: case VK_SPACE:
                if (g_phase == 0) { start_game(); return 0; }
                return 0;
            case VK_ESCAPE: case 'P':
                if (g_phase == 1 && g_game.game_over == 0) { g_phase = 2; play_sfx("click",FALSE); }
                else if (g_phase == 2) { g_phase = 1; play_sfx("click",FALSE); }
                RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE);
                return 0;
            case VK_UP:   case 0x57: if (g_phase==2){g_phase=1;} do_step(0, -1); return 0;
            case VK_DOWN: case 0x53: if (g_phase==2){g_phase=1;} do_step(0, 1); return 0;
            case VK_LEFT: case 0x41: if (g_phase==2){g_phase=1;} do_step(-1, 0); return 0;
            case VK_RIGHT: case 0x44: if (g_phase==2){g_phase=1;} do_step(1, 0); return 0;
            case 'R':
                start_game();
                return 0;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        stop_audio();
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
    g_phase = 0;
    logmsg(L"startup ok");

    hFontTitle = CreateFontW(-42, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontBig = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFont = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    hFontSmall = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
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
    if (!g_bufDC || !g_bufBmp) { logmsg(L"back buffer allocation failed"); return 1; }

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
