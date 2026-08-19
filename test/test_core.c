/* Linux headless test of the core game logic. */
#include <stdio.h>
#include <string.h>
#include "../src/game_logic.h"

static void print_map(Game *g) {
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            char c;
            if (g->hero.alive && g->hero.x == x && g->hero.y == y) c = 'H';
            else if (game_monster_at(g, x, y) >= 0) c = 'M';
            else if (game_item_at(g, x, y) >= 0) c = (g->items[game_item_at(g,x,y)].type==ITEM_HEAL)?'P':'$';
            else if (g->tile[y][x] == TILE_WALL) c = '#';
            else if (g->tile[y][x] == TILE_STAIRS) c = g->stairs_unlocked ? '>' : '=';
            else c = '.';
            putchar(c);
        }
        putchar('\n');
    }
}

/* Manhattan distance */
static int manh(int x1, int y1, int x2, int y2) { int a=x1-x2,b=y1-y2; if(a<0)a=-a; if(b<0)b=-b; return a+b; }

static int nearest_monster(Game *g) {
    int best = -1, bd = 1 << 30;
    for (int i = 0; i < g->monster_count; i++) {
        if (!g->monsters[i].alive) continue;
        int d = manh(g->hero.x, g->hero.y, g->monsters[i].x, g->monsters[i].y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* BFS-based next direction toward target, on the walkable grid. */
static void dir_to(Game *g, int tx, int ty, int *odx, int *ody) {
    static int vist[GRID_H][GRID_W];
    static int px[GRID_H][GRID_W], py[GRID_H][GRID_W];
    int q[GRID_W * GRID_H], head = 0, tail = 0;
    for (int y = 0; y < GRID_H; y++)
        for (int x = 0; x < GRID_W; x++) { vist[y][x] = 0; px[y][x] = 0; py[y][x] = 0; }
    q[tail++] = g->hero.y * GRID_W + g->hero.x;
    vist[g->hero.y][g->hero.x] = 1;
    int dxx[4] = {1,-1,0,0}, dyy[4] = {0,0,1,-1};
    int found = 0, fy = 0, fx = 0;
    while (head < tail && !found) {
        int c = q[head++]; int cy = c / GRID_W, cx = c % GRID_W;
        for (int d = 0; d < 4; d++) {
            int nx = cx + dxx[d], ny = cy + dyy[d];
            if (nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H) continue;
            if (vist[ny][nx]) continue;
            if (g->tile[ny][nx] == TILE_WALL) continue;
            vist[ny][nx] = 1; px[ny][nx] = cx; py[ny][nx] = cy;
            if (nx == tx && ny == ty) { found = 1; fy = ny; fx = nx; break; }
            if (tail < GRID_W * GRID_H) q[tail++] = ny * GRID_W + nx;
        }
    }
    /* walk back to the first step */
    *odx = 0; *ody = 0;
    if (!found) return;
    int cx = fx, cy = fy;
    int guard = 0;
    while (!(px[cy][cx] == g->hero.x && py[cy][cx] == g->hero.y)) {
        int p = px[cy][cx], pp = py[cy][cx];
        if (p < 0 || p >= GRID_W || pp < 0 || pp >= GRID_H || ++guard > 1000) return;
        cx = p; cy = pp;
    }
    *odx = cx - g->hero.x; *ody = cy - g->hero.y;
}

static int play_bot(Game *g, int max_turns) {
    int turns = 0;
    while (g->game_over == 0 && turns < max_turns) {
        int mi = nearest_monster(g);
        int dx = 0, dy = 0;
        if (mi >= 0) {
            dir_to(g, g->monsters[mi].x, g->monsters[mi].y, &dx, &dy);
        } else {
            dir_to(g, g->goal_x, g->goal_y, &dx, &dy);
        }
        if (dx == 0 && dy == 0) { /* stuck; nudge */
            dx = 1;
        }
        game_step(g, dx, dy);
        turns++;
        if (g->hero.hp < 0 || g->hero.hp > 2000) return -1;
    }
    return turns;
}

int main(void) {
    Game g;
    game_init(&g, 12345);
    int turns;

    printf("=== Floor 1 start ===\n");
    print_map(&g);
    printf("HP=%d Atk=%d Floor=%d Monsters=%d\n", g.hero.hp, g.hero.atk, g.hero.floor, g.monster_count);

    turns = play_bot(&g, 40000);
    printf("=== End ===\n");
    print_map(&g);
    printf("game_over=%d floor=%d hp=%d gold=%d turns=%d\n",
           g.game_over, g.hero.floor, g.hero.hp, g.hero.gold, turns);

    int ok = 1;
    if (turns < 0) { printf("FAIL: invalid hp\n"); ok = 0; }
    if (g.game_over != 1 && g.game_over != -1) { printf("FAIL: game did not end\n"); ok = 0; }
    if (g.hero.hp < 0) { printf("FAIL: negative hp\n"); ok = 0; }

    /* ---- targeted unit checks ---- */
    Game u; game_init(&u, 999);
    /* stairs lock: hero should not be able to enter locked stairs */
    u.hero.x = u.goal_x - 1; u.hero.y = u.goal_y;
    game_flick(&u, 1, 0);
    if (u.hero.x == u.goal_x) { printf("FAIL: entered locked stairs\n"); ok = 0; }
    /* force clear: kill all monsters, stairs must unlock */
    for (int i = 0; i < u.monster_count; i++) u.monsters[i].alive = 0;
    game_turn(&u);
    if (!u.stairs_unlocked) { printf("FAIL: stairs not unlocked after clearing\n"); ok = 0; }

    printf(ok ? "TEST PASS\n" : "TEST FAIL\n");
    return ok ? 0 : 1;
}
