#include "game_logic.h"
#include <string.h>

/* ---- tiny xorshift32 PRNG (deterministic, seeded) ---- */
static uint32_t next_rand(Game *g) {
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}
uint32_t game_rand(Game *g) { return next_rand(g); }

static int cell_free_of_entities(Game *g, int x, int y) {
    if (x <= 0 || x >= GRID_W - 1 || y <= 0 || y >= GRID_H - 1) return 0;
    if (g->tile[y][x] == TILE_WALL) return 0;
    if (g->hero.alive && g->hero.x == x && g->hero.y == y) return 0;
    if (game_monster_at(g, x, y) >= 0) return 0;
    if (game_item_at(g, x, y) >= 0) return 0;
    if (x == g->goal_x && y == g->goal_y) return 0;
    return 1;
}

static void build_floor_layout(Game *g, int floor) {
    int y, x;
    for (y = 0; y < GRID_H; y++)
        for (x = 0; x < GRID_W; x++)
            g->tile[y][x] = TILE_EMPTY;
    /* border walls */
    for (x = 0; x < GRID_W; x++) { g->tile[0][x] = TILE_WALL; g->tile[GRID_H-1][x] = TILE_WALL; }
    for (y = 0; y < GRID_H; y++) { g->tile[y][0] = TILE_WALL; g->tile[y][GRID_W-1] = TILE_WALL; }

    /* a few interior pillars (decorative obstacles), deterministic + seeded */
    static const int px[] = {3,6,4,7,2,5};
    static const int py[] = {2,2,4,5,4,6};
    int n = 3 + (int)(next_rand(g) % 3);           /* 3..5 pillars */
    for (int i = 0; i < n; i++) {
        int w = px[(i + (int)(next_rand(g)%3)) % 6];
        int h = py[(i + (int)(next_rand(g)%3)) % 6];
        /* never seal the hero spawn corner or the stairs corner */
        if ((w==1&&h==1)||(w==GRID_W-2&&h==GRID_H-2)) continue;
        /* avoid making a fully sealed pocket: only if at least 2 empty neighbours */
        int empty_n = 0;
        if (g->tile[h][w-1]==TILE_EMPTY) empty_n++;
        if (g->tile[h][w+1]==TILE_EMPTY) empty_n++;
        if (g->tile[h-1][w]==TILE_EMPTY) empty_n++;
        if (g->tile[h+1][w]==TILE_EMPTY) empty_n++;
        if (empty_n < 2) continue;
        g->tile[h][w] = TILE_WALL;
    }
    (void)floor;
}

static void spawn_monsters(Game *g, int floor) {
    int count = 3 + floor;
    if (count > MAX_MONSTERS) count = MAX_MONSTERS;
    g->monster_count = 0;
    for (int i = 0; i < count; i++) {
        Monster *m = &g->monsters[g->monster_count];
        int tries = 0;
        int x, y;
        do {
            x = 1 + (int)(next_rand(g) % (GRID_W - 2));
            y = 1 + (int)(next_rand(g) % (GRID_H - 2));
            tries++;
        } while (!cell_free_of_entities(g, x, y) && tries < 200);
        if (tries >= 200) break;
        MonsterKind kind = M_RAT;
        if (floor >= 5 && (next_rand(g) % 100) < 30) kind = M_BOSS;
        else if (floor >= 3 && (next_rand(g) % 100) < 40) kind = M_GOLEM;
        else if (floor >= 2 && (next_rand(g) % 100) < 45) kind = M_SKELETON;
        else kind = M_RAT;
        int hp, atk;
        switch (kind) {
            case M_RAT:      hp = 10 + 3*floor;  atk = 1 + floor;      break;
            case M_SKELETON: hp = 16 + 4*floor; atk = 2 + floor;      break;
            case M_GOLEM:    hp = 28 + 6*floor; atk = 3 + floor;      break;
            default:         hp = 60 + 12*floor; atk = 5 + 2*floor;   break;
        }
        m->x = x; m->y = y; m->kind = kind;
        m->maxhp = hp; m->hp = hp; m->atk = atk; m->alive = 1;
        g->monster_count++;
    }
}

static void spawn_items(Game *g, int floor) {
    g->item_count = 0;
    int potions = 2 + (floor / 2);
    int golds = 4 + floor;
    for (int i = 0; i < potions; i++) {
        Item *it = &g->items[g->item_count];
        int tries = 0, x, y;
        do { x = 1 + (int)(next_rand(g) % (GRID_W-2)); y = 1 + (int)(next_rand(g) % (GRID_H-2)); tries++; }
        while (!cell_free_of_entities(g, x, y) && tries < 200);
        if (tries >= 200) break;
        it->x = x; it->y = y; it->type = ITEM_HEAL; it->amount = 18 + 4*floor; it->alive = 1;
        g->item_count++;
    }
    for (int i = 0; i < golds; i++) {
        Item *it = &g->items[g->item_count];
        int tries = 0, x, y;
        do { x = 1 + (int)(next_rand(g) % (GRID_W-2)); y = 1 + (int)(next_rand(g) % (GRID_H-2)); tries++; }
        while (!cell_free_of_entities(g, x, y) && tries < 200);
        if (tries >= 200) break;
        it->x = x; it->y = y; it->type = ITEM_GOLD; it->amount = 5 + 3*floor; it->alive = 1;
        g->item_count++;
    }
}

void game_new_floor(Game *g, int floor) {
    g->hero.floor = floor;
    g->monster_count = 0;          /* must be set before spawn_monsters() */
    g->item_count = 0;             /* ...so cell_free_of_entities is safe   */
    build_floor_layout(g, floor);
    /* hero resets to start corner */
    g->hero.x = 1; g->hero.y = 1;
    g->goal_x = GRID_W - 2; g->goal_y = GRID_H - 2;
    g->tile[g->goal_y][g->goal_x] = TILE_STAIRS;
    g->stairs_unlocked = 0;
    spawn_monsters(g, floor);
    spawn_items(g, floor);
    /* small heal bonus when entering a new floor */
    if (g->hero.hp < g->hero.maxhp) {
        g->hero.hp += 8 + 2*floor;
        if (g->hero.hp > g->hero.maxhp) g->hero.hp = g->hero.maxhp;
    }
    g->game_over = 0;
}

void game_init(Game *g, uint32_t seed) {
    memset(g, 0, sizeof(Game));   /* zero the whole struct first */
    g->rng = seed ? seed : 0x9e3779b9u;
    g->hero.x = 1; g->hero.y = 1;
    g->hero.maxhp = 120;
    g->hero.hp = g->hero.maxhp;
    g->hero.atk = 8;
    g->hero.gold = 0;
    g->hero.alive = 1;
    g->hero.floor = 1;
    game_new_floor(g, 1);
}

int game_monster_at(Game *g, int x, int y) {
    for (int i = 0; i < g->monster_count; i++)
        if (g->monsters[i].alive && g->monsters[i].x == x && g->monsters[i].y == y) return i;
    return -1;
}
int game_item_at(Game *g, int x, int y) {
    for (int i = 0; i < g->item_count; i++)
        if (g->items[i].alive && g->items[i].x == x && g->items[i].y == y) return i;
    return -1;
}
int game_tile_blocked(Game *g, int x, int y) {
    if (x < 0 || x >= GRID_W || y < 0 || y >= GRID_H) return 1;
    return g->tile[y][x] == TILE_WALL;
}

/* knock the monster one tile away from (dx,dy); returns 1 if it moved */
static int knock_monster(Game *g, Monster *m, int dx, int dy) {
    int nx = m->x + dx, ny = m->y + dy;
    if (!game_tile_blocked(g, nx, ny) &&
        game_monster_at(g, nx, ny) < 0 &&
        game_item_at(g, nx, ny) < 0 &&
        !(g->hero.x == nx && g->hero.y == ny)) {
        m->x = nx; m->y = ny;
        return 1;
    }
    return 0;
}

static void hero_hurt(Game *g, int dmg) {
    if (dmg < 0) dmg = 0;
    g->hero.hp -= dmg;
    if (g->hero.hp <= 0) { g->hero.hp = 0; g->hero.alive = 0; g->game_over = -1; }
}

static void try_collect_item(Game *g) {
    int idx = game_item_at(g, g->hero.x, g->hero.y);
    if (idx < 0) return;
    Item *it = &g->items[idx];
    if (it->type == ITEM_HEAL) {
        g->hero.hp += it->amount;
        if (g->hero.hp > g->hero.maxhp) g->hero.hp = g->hero.maxhp;
    } else {
        g->hero.gold += it->amount;
    }
    it->alive = 0;
}

/* shared: hero strikes a monster standing at distance (dx,dy) */
static void attack_monster(Game *g, Monster *m, int dx, int dy) {
    m->hp -= g->hero.atk;
    if (m->hp <= 0) {
        m->alive = 0;
        g->hero.gold += 4 + g->hero.floor;              /* reward */
    } else {
        hero_hurt(g, m->atk);                           /* counter */
        knock_monster(g, m, dx, dy);
    }
}

/* returns 1 if hero did something (moved or attacked) */
static int hero_slide(Game *g, int dx, int dy) {
    int moved = 0;
    for (;;) {
        int nx = g->hero.x + dx, ny = g->hero.y + dy;
        if (game_tile_blocked(g, nx, ny)) break;               /* wall -> stop */
        if (g->tile[ny][nx] == TILE_STAIRS) {
            if (g->stairs_unlocked) {
                g->hero.x = nx; g->hero.y = ny;
                moved = 1;
                break;
            }
            break;                                              /* locked */
        }
        int mi = game_monster_at(g, nx, ny);
        if (mi >= 0) {                                          /* combat */
            /* The hero stops just in front of the monster and strikes it,
             * so the two never end up stacked on the same tile. */
            attack_monster(g, &g->monsters[mi], dx, dy);
            moved = 1;
            break;
        }
        g->hero.x = nx; g->hero.y = ny;                         /* free move */
        moved = 1;
        try_collect_item(g);
        if (!g->hero.alive) break;
    }
    return moved;
}

void game_flick(Game *g, int dx, int dy) {
    if (g->game_over != 0 || !g->hero.alive) return;
    if (dx == 0 && dy == 0) return;
    /* normalize to axis */
    if (dx != 0 && dy != 0) { if (dx > 0) dx = 1; else dx = -1; if (dy > 0) dy = 1; else dy = -1; }
    else { if (dx > 0) dx = 1; else if (dx < 0) dx = -1; if (dy > 0) dy = 1; else if (dy < 0) dy = -1; }

    int did = hero_slide(g, dx, dy);
    if (did) game_turn(g);

    /* stairs reached? */
    if (g->tile[g->hero.y][g->hero.x] == TILE_STAIRS && g->stairs_unlocked && g->game_over == 0) {
        if (g->hero.floor >= MAX_FLOOR) { g->game_over = 1; }   /* victory */
        else game_new_floor(g, g->hero.floor + 1);
    }
}

void game_step(Game *g, int dx, int dy) {
    if (g->game_over != 0 || !g->hero.alive) return;
    int nx = g->hero.x + dx, ny = g->hero.y + dy;
    if (game_tile_blocked(g, nx, ny)) return;
    if (g->tile[ny][nx] == TILE_STAIRS && !g->stairs_unlocked) return;
    int mi = game_monster_at(g, nx, ny);
    if (mi >= 0) {
        attack_monster(g, &g->monsters[mi], dx, dy);
    } else {
        g->hero.x = nx; g->hero.y = ny;
        try_collect_item(g);
    }
    if (!g->hero.alive) return;
    game_turn(g);
    if (g->tile[g->hero.y][g->hero.x] == TILE_STAIRS && g->stairs_unlocked && g->game_over == 0) {
        if (g->hero.floor >= MAX_FLOOR) g->game_over = 1;
        else game_new_floor(g, g->hero.floor + 1);
    }
}

/* check whether every monster is dead -> unlock stairs */
static void update_stairs(Game *g) {
    if (g->stairs_unlocked) return;
    for (int i = 0; i < g->monster_count; i++)
        if (g->monsters[i].alive) return;
    g->stairs_unlocked = 1;
}

void game_turn(Game *g) {
    update_stairs(g);
    for (int i = 0; i < g->monster_count; i++) {
        Monster *m = &g->monsters[i];
        if (!m->alive || !g->hero.alive) continue;
        int dx = 0, dy = 0;
        if (g->hero.x > m->x) dx = 1; else if (g->hero.x < m->x) dx = -1;
        if (g->hero.y > m->y) dy = 1; else if (g->hero.y < m->y) dy = -1;
        /* if already adjacent, attack */
        int adx = m->x - g->hero.x, ady = m->y - g->hero.y;
        if (adx < 0) adx = -adx;
        if (ady < 0) ady = -ady;
        if ((adx + ady) == 1) {
            hero_hurt(g, m->atk);
            continue;
        }
        /* monsters hesitate ~15% of the time, so they don't all swarm */
        if ((next_rand(g) % 100) < 15) continue;
        /* try to move one step closer (prefer the axis with larger gap) */
        int tried_primary = 0;
        if (dx != 0 && dy != 0) {
            if ((g->hero.x - m->x) * (g->hero.x - m->x) >= (g->hero.y - m->y) * (g->hero.y - m->y)) {
                /* primary horizontal */
                if (!game_tile_blocked(g, m->x + dx, m->y) && game_monster_at(g, m->x + dx, m->y) < 0 &&
                    !(g->hero.x == m->x + dx && g->hero.y == m->y)) { m->x += dx; }
                else if (!game_tile_blocked(g, m->x, m->y + dy) && game_monster_at(g, m->x, m->y + dy) < 0 &&
                    !(g->hero.x == m->x && g->hero.y == m->y + dy)) { m->y += dy; }
                tried_primary = 1;
            }
        }
        if (!tried_primary) {
            if (!game_tile_blocked(g, m->x + dx, m->y) && game_monster_at(g, m->x + dx, m->y) < 0 &&
                !(g->hero.x == m->x + dx && g->hero.y == m->y)) m->x += dx;
            else if (!game_tile_blocked(g, m->x, m->y + dy) && game_monster_at(g, m->x, m->y + dy) < 0 &&
                !(g->hero.x == m->x && g->hero.y == m->y + dy)) m->y += dy;
        }
    }
    if (g->hero.alive) update_stairs(g);
}
