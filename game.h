#ifndef GAME_H
#define GAME_H

#include <windows.h>

/* ================= 想改游戏，先来这里改这几个数 ================= */
#define WIN_W 820            /* 窗口画面宽度 */
#define WIN_H 660            /* 窗口画面高度 */
#define SS   2               /* 画的时候放大几倍再缩回去（越大越细腻，也越慢） */

#define HOLE_COLS 3          /* 洞横着几个 */
#define HOLE_ROWS 3          /* 洞竖着几个 */
#define HOLE_N    (HOLE_COLS * HOLE_ROWS)

#define ROUND_TIME 30        /* 一局多少秒 */

/* 地鼠的几种状态 */
#define M_HIDDEN  0
#define M_RISING  1
#define M_UP      2
#define M_FALLING 3
#define M_HIT     4          /* 被打中了，正在转晕 */

typedef struct {
    int state;
    int t;          /* 冒出进度：0 = 全在洞里，100 = 全露出来 */
    int timer;      /* 状态计时（毫秒） */
    int stay;       /* 这次露出来待多久（毫秒） */
} Mole;

typedef struct {
    HWND hwnd;
    int  running;
    int  selftest;      /* 1 = 跑 1.2 秒自动退出，给我自检用 */

    /* 分数 */
    int score;
    int best;
    int combo;
    int max_combo;
    int hits;
    int misses;

    int phase;          /* 0 = 还没开始  1 = 正在玩  2 = 时间到 */
    int time_left;      /* 这一局还剩多少毫秒 */

    Mole mole[HOLE_N];
    int  spawn_timer;   /* 还有多久冒下一只 */
    int  spawn_gap;     /* 这次隔多久冒下一只 */

    int mouse_x, mouse_y;   /* 鼠标在画面里的位置 */
    int swing;              /* 挥锤动画还剩多少毫秒：0 = 收着，> 0 = 正在挥 */
    int swing_fired;        /* 这一锤是不是已经落地了 */
    int swing_x, swing_y;   /* 这一锤砸在哪儿 */

    /* 砸下去那一下的冲击特效 */
    int fx_life;            /* 还剩多少毫秒，<= 0 就不画 */
    int fx_x, fx_y;         /* 砸在哪儿 */
    int fx_hit;             /* 1 = 砸到地鼠了，0 = 砸空 */

    /* 飘上去的 "+10" 小字，最多 16 条同时存在 */
    int fx[16], fy[16], fval[16], flife[16];
} Game;

/* mole.c 提供 */
void Scene_Init(void);
void Scene_Cleanup(void);
void Scene_Draw(HDC back, Game *g);         /* 背景、洞、地鼠、锤子（图形部分） */
void Scene_Text(HDC dc, Game *g);           /* 分数、时间、开始/结束字（文字部分） */
void Game_Start(Game *g);
void Game_Update(Game *g, int dt);
void Game_Click(Game *g, int mx, int my);
void Hole_Pos(int i, int *x, int *y);       /* 第 i 个洞的中心点 */
int  Mole_Init(void);
void Mole_Cleanup(void);
int  Best_Load(void);
void Best_Save(int v);

#endif
