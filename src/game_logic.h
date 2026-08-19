/* Dungeon Flicker (Fa) — platform-independent core game logic.
 * No OS / rendering dependencies so it can be unit-tested on any platform
 * and reused by the Windows (Win32) front-end. */
#ifndef GAME_LOGIC_H
#define GAME_LOGIC_H

#include <stdint.h>

#define GRID_W 10
#define GRID_H 8
#define MAX_MONSTERS 16
#define MAX_ITEMS 16
#define MAX_FLOOR 5

typedef enum { TILE_EMPTY = 0, TILE_WALL = 1, TILE_STAIRS = 2 } TileType;

typedef enum { M_RAT = 0, M_SKELETON = 1, M_GOLEM = 2, M_BOSS = 3 } MonsterKind;
typedef enum { ITEM_HEAL = 0, ITEM_GOLD = 1 } ItemType;

typedef struct {
    int x, y;
    int hp, maxhp, atk;
    int gold;          /* collected treasure = score */
    int floor;
    int alive;
} Hero;

typedef struct {
    int x, y;
    MonsterKind kind;
    int hp, maxhp, atk;
    int alive;
} Monster;

typedef struct {
    int x, y;
    ItemType type;
    int amount;
    int alive;
} Item;

typedef struct {
    TileType tile[GRID_H][GRID_W];
    Hero hero;
    Monster monsters[MAX_MONSTERS];
    int monster_count;
    Item items[MAX_ITEMS];
    int item_count;
    int goal_x, goal_y;
    int stairs_unlocked;
    int game_over;      /* 0 = playing, 1 = victory, -1 = defeat */
    uint32_t rng;
} Game;

void  game_init(Game *g, uint32_t seed);
void  game_new_floor(Game *g, int floor);
/* Flick the hero in one of the 4 axis directions (dx,dy must be -1,0,+1,
 * exactly one non-zero). Slides until blocked / combat / stairs. */
void  game_flick(Game *g, int dx, int dy);
/* Let every monster take one turn. */
void  game_turn(Game *g);
/* Move the hero exactly one tile (arrow keys). */
void  game_step(Game *g, int dx, int dy);

int   game_monster_at(Game *g, int x, int y);   /* index or -1 */
int   game_item_at(Game *g, int x, int y);      /* index or -1 */
int   game_tile_blocked(Game *g, int x, int y);

#endif
