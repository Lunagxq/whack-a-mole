/*
 * breakout.c —— 打砖块
 *
 * 纯 C + Win32 GDI 手写，画面全部由代码绘制，不加载任何图片素材。
 *
 * 编译（三选一，在文件所在目录执行）：
 *   gcc breakout.c -o breakout.exe -lgdi32 -luser32 -lkernel32 -mwindows
 *   tcc breakout.c -o breakout.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows
 *   cl  breakout.c /Fe:breakout.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS
 *
 * 操作：鼠标左右移动挡板，左键或空格发球，Esc 退出。
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define WIN_W  760
#define WIN_H  580
#define SS     2

#define PADDLE_W   116
#define PADDLE_H   16
#define PADDLE_Y   (WIN_H - 54)

#define BALL_R     9

#define BRICK_COLS 10
#define BRICK_ROWS 6
#define BRICK_GAP  6
#define BRICK_LEFT 38
#define BRICK_TOP  96
#define BRICK_H    26

#define ST_READY 0
#define ST_PLAY  1
#define ST_OVER  2

typedef struct {
    HWND   hwnd;
    float  px;              /* 挡板左上角 x */
    float  bx, by;          /* 球心 */
    float  vx, vy;
    float  speed;
    int    bricks[BRICK_ROWS][BRICK_COLS];
    int    alive;           /* 还剩多少块砖 */
    int    score, best, lives, level;
    int    state;
    int    running, selftest, demo;
    int    mouse_x;
    int    flash;           /* 打中砖块的白闪 */
    int    flash_x, flash_y;
    float  trail_x[10], trail_y[10];
    int    trail_n;
} Game;

static Game g;

/* ============================ 小工具 ============================ */

static const wchar_t *U8(const char *s)
{
    static wchar_t buf[8][512];
    static int idx = 0;
    wchar_t *out = buf[idx++ & 7];
    int i = 0, o = 0;
    unsigned char c;

    while (s[i] && o < 500) {
        c = (unsigned char)s[i];
        if (c < 0x80) { out[o++] = (wchar_t)c; i++; }
        else if ((c & 0xE0) == 0xC0) {
            out[o++] = (wchar_t)(((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F));
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            out[o++] = (wchar_t)(((c & 0x0F) << 12)
                     | (((unsigned char)s[i + 1] & 0x3F) << 6)
                     | ((unsigned char)s[i + 2] & 0x3F));
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            unsigned int cp = ((c & 0x07) << 18)
                            | (((unsigned char)s[i + 1] & 0x3F) << 12)
                            | (((unsigned char)s[i + 2] & 0x3F) << 6)
                            | ((unsigned char)s[i + 3] & 0x3F);
            cp -= 0x10000;
            out[o++] = (wchar_t)(0xD800 + (cp >> 10));
            out[o++] = (wchar_t)(0xDC00 + (cp & 0x3FF));
            i += 4;
        } else { i++; }
    }
    out[o] = 0;
    return out;
}

static HFONT MakeFont(int size, int bold)
{
    return CreateFontW(-size, 0, 0, 0, bold ? 700 : 400, 0, 0, 0,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       L"Microsoft YaHei");
}

static int LoadBest(void)
{
    FILE *f = fopen("breakout_best.txt", "r");
    int v = 0;
    if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
    return v;
}

static void SaveBest(int v)
{
    FILE *f = fopen("breakout_best.txt", "w");
    if (f) { fprintf(f, "%d", v); fclose(f); }
}

/* ============================ 画图工具 ============================ */

static void FillBox(HDC dc, int x, int y, int w, int h, HBRUSH br)
{
    RECT r;
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    FillRect(dc, &r, br);
}

static void RoundBox(HDC dc, int x, int y, int w, int h, int rad, HBRUSH br)
{
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, x, y, x + w, y + h, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}

static void Dot(HDC dc, int cx, int cy, int r, HBRUSH br)
{
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}

/* ============================ 游戏逻辑 ============================ */

static float BrickW(void)
{
    return (float)(WIN_W - 2 * BRICK_LEFT - (BRICK_COLS - 1) * BRICK_GAP) / BRICK_COLS;
}

static float BrickX(int c) { return BRICK_LEFT + c * (BrickW() + BRICK_GAP); }
static float BrickY(int r) { return BRICK_TOP + r * (BRICK_H + BRICK_GAP); }

static void ResetBall(Game *g)
{
    g->bx = g->px + PADDLE_W / 2.0f;
    g->by = PADDLE_Y - BALL_R - 2;
    g->vx = 0;
    g->vy = 0;
    g->trail_n = 0;
    g->state = ST_PLAY;
    g->speed = 0.0f;
}

static void NewLevel(Game *g, int level)
{
    int r, c;
    g->level = level;
    g->alive = 0;
    for (r = 0; r < BRICK_ROWS; r++)
        for (c = 0; c < BRICK_COLS; c++) {
            /* 越靠上留得越结实：第一关最上面一行挖掉几块，后面补满 */
            g->bricks[r][c] = 1;
            g->alive++;
        }
    if (level == 1) {
        for (c = 0; c < BRICK_COLS; c++) {
            if (c % 4 == 0) { g->bricks[0][c] = 0; g->alive--; }
        }
    }
    g->px = (WIN_W - PADDLE_W) / 2.0f;
    ResetBall(g);
}

static void GameStart(Game *g)
{
    g->score = 0;
    g->lives = 3;
    g->flash = 0;
    NewLevel(g, 1);
}

static void Launch(Game *g)
{
    float sp = 6.2f + 0.5f * (float)(g->level - 1);
    float a = (float)(rand() % 60 - 30) * 3.14159f / 180.0f;   /* 出球角度带点随机 */
    g->vx = sp * (float)sin(a + 1.5707963f * 0.55f);
    g->vy = -sp * (float)cos(a * 0.6f);
    if (g->vy > -3.0f) g->vy = -3.0f;
    g->speed = sp;
}

static void LoseBall(Game *g)
{
    g->lives--;
    if (g->lives <= 0) {
        g->state = ST_OVER;
        if (g->score > g->best) { g->best = g->score; SaveBest(g->best); }
    } else {
        ResetBall(g);
    }
}

/* 球和一块砖做碰撞检测，命中返回 1 */
static int HitBrick(Game *g, int r, int c)
{
    float x0 = BrickX(c), y0 = BrickY(r);
    float x1 = x0 + BrickW(), y1 = y0 + BRICK_H;
    float nx = g->bx, ny = g->by;
    float dx, dy, dist;

    if (nx < x0) nx = x0; else if (nx > x1) nx = x1;
    if (ny < y0) ny = y0; else if (ny > y1) ny = y1;

    dx = g->bx - nx;
    dy = g->by - ny;
    dist = dx * dx + dy * dy;
    if (dist > (float)BALL_R * BALL_R) return 0;

    /* 从哪个方向撞进去的，就往哪个方向弹 */
    if (dist > 0.0001f) {
        if (dx * dx > dy * dy) g->vx = (dx > 0) ? (float)fabs(g->vx) : -(float)fabs(g->vx);
        else                   g->vy = (dy > 0) ? (float)fabs(g->vy) : -(float)fabs(g->vy);
    } else {
        g->vy = -g->vy;
    }

    g->bricks[r][c] = 0;
    g->alive--;
    g->score += 10 * (BRICK_ROWS - r);
    g->flash = 120;
    g->flash_x = (int)((x0 + x1) / 2);
    g->flash_y = (int)((y0 + y1) / 2);
    return 1;
}

static void Step(Game *g, float dt)
{
    float nx, ny;
    int r, c, i;

    if (g->vx == 0 && g->vy == 0) {
        /* 球还贴在挡板上，跟着挡板走 */
        g->bx = g->px + PADDLE_W / 2.0f;
        g->by = PADDLE_Y - BALL_R - 2;
        return;
    }

    nx = g->bx + g->vx * dt;
    ny = g->by + g->vy * dt;

    /* 左右墙 */
    if (nx < BALL_R)          { nx = BALL_R; g->vx = (float)fabs(g->vx); }
    if (nx > WIN_W - BALL_R)  { nx = WIN_W - BALL_R; g->vx = -(float)fabs(g->vx); }
    /* 天花板 */
    if (ny < BALL_R + 46)     { ny = BALL_R + 46; g->vy = (float)fabs(g->vy); }

    g->bx = nx;
    g->by = ny;

    /* 挡板 */
    if (g->vy > 0 && g->by + BALL_R >= PADDLE_Y && g->by + BALL_R <= PADDLE_Y + PADDLE_H + 6) {
        if (g->bx >= g->px - BALL_R && g->bx <= g->px + PADDLE_W + BALL_R) {
            float rel = (g->bx - (g->px + PADDLE_W / 2)) / (PADDLE_W / 2);  /* -1 ~ 1 */
            float ang = rel * 1.05f;                                        /* 最多偏 60 度 */
            g->vy = -(float)fabs(g->vy);
            g->vx = g->speed * (float)sin(ang);
            g->vy = -g->speed * (float)cos(ang);
            g->by = PADDLE_Y - BALL_R - 1;
        }
    }

    /* 掉出底部 */
    if (g->by > WIN_H + 40) { LoseBall(g); return; }

    /* 砖块 */
    for (r = 0; r < BRICK_ROWS; r++)
        for (c = 0; c < BRICK_COLS; c++)
            if (g->bricks[r][c] && HitBrick(g, r, c)) return;

    /* 拖尾 */
    for (i = 9; i > 0; i--) {
        g->trail_x[i] = g->trail_x[i - 1];
        g->trail_y[i] = g->trail_y[i - 1];
    }
    g->trail_x[0] = g->bx;
    g->trail_y[0] = g->by;
    if (g->trail_n < 10) g->trail_n++;

    /* 过关 */
    if (g->alive <= 0) NewLevel(g, g->level + 1);
}

static void Update(Game *g, int ms)
{
    int i;
    if (g->flash > 0) g->flash -= ms;

    if (g->demo) {
        float want = g->bx - PADDLE_W / 2.0f;
        if (g->vx == 0 && g->vy == 0) Launch(g);
        g->px += (want - g->px) * 0.35f;
        if (g->px < 0) g->px = 0;
        if (g->px > WIN_W - PADDLE_W) g->px = WIN_W - PADDLE_W;
    }

    if (g->state != ST_PLAY) return;

    /* 分 4 个子步，球快的时候不会穿墙穿砖 */
    for (i = 0; i < 4; i++) {
        float dt = (float)ms / 4.0f / 16.6667f;
        if (dt > 1.6f) dt = 1.6f;
        Step(g, dt);
        if (g->state != ST_PLAY) break;
    }
}

/* ============================ 画面 ============================ */

static HBRUSH g_brBrick[BRICK_ROWS];
static HBRUSH g_brPaddle, g_brPaddleHi, g_brBall, g_brGlow, g_brCard;
static HBRUSH g_brTrail[10];
static HBITMAP g_back_bmp, g_back_old;
static HDC     g_back_dc;
static HBITMAP g_bg_bmp, g_bg_old;
static HDC     g_bg_dc;
static HFONT   g_fBig, g_fMid, g_fSmall, g_fTitle, g_fBody;

static void BuildBackdrop(void)
{
    int y, i;
    HBRUSH br;
    unsigned int seed = 20261127u;

    if (g_bg_dc != NULL) return;

    g_bg_dc  = CreateCompatibleDC(NULL);
    g_bg_bmp = CreateCompatibleBitmap(GetDC(NULL), WIN_W * SS, WIN_H * SS);
    g_bg_old = (HBITMAP)SelectObject(g_bg_dc, g_bg_bmp);
    SetMapMode(g_bg_dc, MM_ANISOTROPIC);
    SetWindowExtEx(g_bg_dc, WIN_W, WIN_H, NULL);
    SetViewportExtEx(g_bg_dc, WIN_W * SS, WIN_H * SS, NULL);

    /* 夜空渐变 */
    for (y = 0; y < WIN_H; y++) {
        int r = 18 + y * 14 / WIN_H;
        int gg = 24 + y * 18 / WIN_H;
        int b = 48 + y * 26 / WIN_H;
        br = CreateSolidBrush(RGB(r, gg, b));
        FillBox(g_bg_dc, 0, y, WIN_W, 1, br);
        DeleteObject(br);
    }

    /* 星星 */
    for (i = 0; i < 90; i++) {
        int sx, sy, sr;
        seed = seed * 1103515245u + 12345u;
        sx = (int)((seed >> 16) % WIN_W);
        seed = seed * 1103515245u + 12345u;
        sy = (int)((seed >> 16) % (WIN_H - 120));
        sr = (i % 5 == 0) ? 2 : 1;
        br = CreateSolidBrush(RGB(150 + (i * 7) % 80, 170 + (i * 5) % 70, 220));
        Dot(g_bg_dc, sx, sy + 30, sr, br);
        DeleteObject(br);
    }
}

static void Scene_Init(void)
{
    g_fBig   = MakeFont(34, 1);
    g_fMid   = MakeFont(20, 1);
    g_fSmall = MakeFont(13, 0);
    g_fTitle = MakeFont(32, 1);
    g_fBody  = MakeFont(17, 0);

    /* 六行砖块：红橙黄绿青紫，越靠上越值钱 */
    g_brBrick[0] = CreateSolidBrush(RGB(239, 83, 80));
    g_brBrick[1] = CreateSolidBrush(RGB(255, 138, 101));
    g_brBrick[2] = CreateSolidBrush(RGB(255, 202, 40));
    g_brBrick[3] = CreateSolidBrush(RGB(102, 187, 106));
    g_brBrick[4] = CreateSolidBrush(RGB(77, 208, 225));
    g_brBrick[5] = CreateSolidBrush(RGB(171, 132, 230));

    g_brPaddle   = CreateSolidBrush(RGB(38, 198, 218));
    g_brPaddleHi = CreateSolidBrush(RGB(178, 235, 242));
    g_brBall     = CreateSolidBrush(RGB(255, 255, 255));
    g_brGlow     = CreateSolidBrush(RGB(120, 200, 230));
    g_brCard     = CreateSolidBrush(RGB(28, 34, 56));

    {
        int i;
        int a[10] = { 90, 120, 150, 175, 195, 210, 220, 228, 234, 240 };
        for (i = 0; i < 10; i++)
            g_brTrail[i] = CreateSolidBrush(RGB(a[i] / 3, a[i] / 2 + 20, a[i]));
    }

    BuildBackdrop();
}

static void Scene_Cleanup(void)
{
    int i;
    for (i = 0; i < BRICK_ROWS; i++) DeleteObject(g_brBrick[i]);
    for (i = 0; i < 10; i++) DeleteObject(g_brTrail[i]);
    DeleteObject(g_brPaddle); DeleteObject(g_brPaddleHi);
    DeleteObject(g_brBall);   DeleteObject(g_brGlow);
    DeleteObject(g_brCard);
    DeleteObject(g_fBig);  DeleteObject(g_fMid);  DeleteObject(g_fSmall);
    DeleteObject(g_fTitle); DeleteObject(g_fBody);
    if (g_bg_dc) {
        SelectObject(g_bg_dc, g_bg_old);
        DeleteObject(g_bg_bmp);
        DeleteDC(g_bg_dc);
        g_bg_dc = NULL;
    }
}

static void DrawScene(HDC dc, Game *g)
{
    int r, c, i;
    float bw = BrickW();

    /* 夜空背景 */
    BitBlt(dc, 0, 0, WIN_W, WIN_H, g_bg_dc, 0, 0, SRCCOPY);

    /* 砖块 */
    for (r = 0; r < BRICK_ROWS; r++) {
        for (c = 0; c < BRICK_COLS; c++) {
            float x, y;
            if (!g->bricks[r][c]) continue;
            x = BrickX(c);
            y = BrickY(r);
            RoundBox(dc, (int)x, (int)y, (int)bw, BRICK_H, 8, g_brBrick[r]);
            /* 上面一条高光，看起来有点厚度 */
            RoundBox(dc, (int)x + 5, (int)y + 4, (int)bw - 10, 4, 4, g_brPaddleHi);
        }
    }

    /* 打中砖块的白圈 */
    if (g->flash > 0) {
        int k = 120 - g->flash;
        int rad = 12 + k / 3;
        HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 255, 255));
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, g->flash_x - rad, g->flash_y - rad, g->flash_x + rad, g->flash_y + rad);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(pen);
    }

    /* 球拖尾 */
    for (i = g->trail_n - 1; i >= 0; i--) {
        int rr = BALL_R - i * 7 / 10;
        if (rr < 2) rr = 2;
        Dot(dc, (int)g->trail_x[i], (int)g->trail_y[i], rr, g_brTrail[i]);
    }

    /* 球 */
    Dot(dc, (int)g->bx, (int)g->by, BALL_R, g_brBall);

    /* 挡板 */
    RoundBox(dc, (int)g->px, PADDLE_Y, PADDLE_W, PADDLE_H, 10, g_brPaddle);
    RoundBox(dc, (int)g->px + 8, PADDLE_Y + 3, PADDLE_W - 16, 4, 4, g_brPaddleHi);

    /* 生命：小球图标在右下角 */
    for (i = 0; i < g->lives; i++)
        Dot(dc, WIN_W - 30 - i * 22, WIN_H - 22, 6, g_brBall);

    /* 开始 / 结束卡片底板 */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2, cy = WIN_H / 2;
        RoundBox(dc, cx - 223, cy - 103, 450, 210, 20, g_brCard);
        RoundBox(dc, cx - 220, cy - 106, 450, 210, 20, g_brCard);
    }
}

static void DrawTexts(HDC dc, Game *g)
{
    wchar_t buf[128];
    RECT r;
    HGDIOBJ old;

    SetBkMode(dc, TRANSPARENT);

    /* 分数 */
    old = SelectObject(dc, g_fBig);
    SetTextColor(dc, RGB(236, 239, 241));
    wsprintfW(buf, L"%d", g->score);
    r.left = 26; r.top = 8; r.right = 220; r.bottom = 46;
    DrawTextW(dc, buf, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    old = SelectObject(dc, g_fSmall);
    SetTextColor(dc, RGB(120, 144, 156));
    r.top = 46; r.bottom = 68;
    DrawTextW(dc, U8("得分"), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 关卡 */
    old = SelectObject(dc, g_fMid);
    SetTextColor(dc, RGB(255, 202, 40));
    wsprintfW(buf, U8("第 %d 关"), g->level);
    r.left = 200; r.top = 16; r.right = 400; r.bottom = 50;
    DrawTextW(dc, buf, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 最高分 */
    old = SelectObject(dc, g_fMid);
    SetTextColor(dc, RGB(144, 164, 174));
    wsprintfW(buf, U8("最高 %d"), g->best);
    r.left = WIN_W - 260; r.top = 16; r.right = WIN_W - 26; r.bottom = 50;
    DrawTextW(dc, buf, -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    old = SelectObject(dc, g_fSmall);
    SetTextColor(dc, RGB(96, 125, 139));
    r.top = 52; r.bottom = 74;
    DrawTextW(dc, U8("鼠标移动挡板  ·  左键 / 空格 发球"), -1, &r,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* 卡片文字 */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2;
        int cy = WIN_H / 2;

        old = SelectObject(dc, g_fTitle);
        SetTextColor(dc, RGB(236, 239, 241));
        r.left = cx - 220; r.top = cy - 86; r.right = cx + 230; r.bottom = cy - 30;
        DrawTextW(dc, g->state == ST_READY ? U8("打砖块") : U8("游戏结束"), -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        old = SelectObject(dc, g_fBody);
        SetTextColor(dc, RGB(144, 164, 174));
        r.top = cy - 24; r.bottom = cy + 10;
        if (g->state == ST_OVER) {
            wsprintfW(buf, U8("本局得分 %d  ·  打到第 %d 关"), g->score, g->level);
            DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            DrawTextW(dc, U8("清掉所有砖块过关，别让球掉下去"), -1, &r,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        r.top = cy + 24; r.bottom = cy + 62;
        SetTextColor(dc, RGB(38, 198, 218));
        DrawTextW(dc, g->state == ST_OVER ? U8("按空格再来一局") : U8("按空格开始"), -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(dc, old);
}

/* ============================ 窗口 ============================ */

static void Paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    if (g_back_dc == NULL) {
        g_back_dc  = CreateCompatibleDC(dc);
        g_back_bmp = CreateCompatibleBitmap(dc, WIN_W * SS, WIN_H * SS);
        g_back_old = (HBITMAP)SelectObject(g_back_dc, g_back_bmp);
        SetMapMode(g_back_dc, MM_ANISOTROPIC);
        SetWindowExtEx(g_back_dc, WIN_W, WIN_H, NULL);
        SetViewportExtEx(g_back_dc, WIN_W * SS, WIN_H * SS, NULL);
    }

    DrawScene(g_back_dc, &g);

    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchBlt(dc, 0, 0, WIN_W, WIN_H, g_back_dc, 0, 0, WIN_W, WIN_H, SRCCOPY);

    DrawTexts(dc, &g);
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        Paint(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
        g.mouse_x = (int)(short)LOWORD(lp);
        if (!g.demo && (g.state == ST_PLAY || g.state == ST_READY)) {
            g.px = (float)g.mouse_x - PADDLE_W / 2.0f;
            if (g.px < 0) g.px = 0;
            if (g.px > WIN_W - PADDLE_W) g.px = WIN_W - PADDLE_W;
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (g.state == ST_PLAY && g.vx == 0 && g.vy == 0) Launch(&g);
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { g.running = 0; DestroyWindow(hwnd); }
        else if (wp == VK_SPACE) {
            if (g.state == ST_READY || g.state == ST_OVER) GameStart(&g);
            else if (g.vx == 0 && g.vy == 0) Launch(&g);
        }
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE hprev, LPSTR cmdline, int show)
{
    WNDCLASSW wc;
    RECT rc;
    MSG msg;
    int width, height;
    DWORD last, now, t0;

    memset(&wc, 0, sizeof(wc));
    memset(&g, 0, sizeof(g));
    g.selftest = (strstr(cmdline, "--selftest") != NULL);
    g.demo     = (strstr(cmdline, "--demo") != NULL);

    g.best = LoadBest();
    g.lives = 3;
    g.level = 1;
    g.state = ST_READY;
    g.px = (WIN_W - PADDLE_W) / 2.0f;
    srand((unsigned)GetTickCount());

    Scene_Init();
    if (g.selftest || g.demo) { GameStart(&g); Launch(&g); }

    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hinst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"BreakoutGameWnd";
    if (!RegisterClassW(&wc)) return 3;

    rc.left = 0; rc.top = 0; rc.right = WIN_W; rc.bottom = WIN_H;
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);
    width  = rc.right - rc.left;
    height = rc.bottom - rc.top;

    g.hwnd = CreateWindowW(L"BreakoutGameWnd", U8("打砖块"),
                           WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                           NULL, NULL, hinst, NULL);
    if (g.hwnd == NULL) return 4;

    ShowWindow(g.hwnd, show);
    UpdateWindow(g.hwnd);

    g.running = 1;
    t0 = GetTickCount();
    last = t0;

    while (g.running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g.running = 0; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g.running) break;

        now = GetTickCount();
        Update(&g, (int)(now - last));
        last = now;

        if (!g.selftest) {
            InvalidateRect(g.hwnd, NULL, FALSE);
            UpdateWindow(g.hwnd);
        } else if (now - t0 > 1500) {
            break;
        }
        Sleep(14);
    }

    if (g.selftest) {
        FILE *f = fopen("selftest_ok.txt", "w");
        if (f) {
            fprintf(f, "ok score=%d lives=%d alive=%d state=%d", g.score, g.lives, g.alive, g.state);
            fclose(f);
        }
    }

    if (g_back_dc) {
        SelectObject(g_back_dc, g_back_old);
        DeleteObject(g_back_bmp);
        DeleteDC(g_back_dc);
        g_back_dc = NULL;
    }
    Scene_Cleanup();
    return 0;
}
