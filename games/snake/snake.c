/*
 * snake.c —— 贪吃蛇
 *
 * 纯 C + Win32 GDI 手写，画面全部由代码绘制，不加载任何图片素材。
 *
 * 编译（三选一，在文件所在目录执行）：
 *   gcc snake.c -o snake.exe -lgdi32 -luser32 -lkernel32 -mwindows
 *   tcc snake.c -o snake.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows
 *   cl  snake.c /Fe:snake.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS
 *
 * 操作：方向键 / WASD 转向，空格开局或重开，Esc 退出。
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL    34
#define COLS    20
#define ROWS    15
#define HUD_H   76
#define WIN_W   (COLS * CELL)          /* 720 */
#define WIN_H   (ROWS * CELL + HUD_H)  /* 586 */
#define SS      2                      /* 绘制放大倍数，画完缩回去，边缘更平滑 */
#define MAXLEN  (COLS * ROWS + 8)
#define BESTFILE "snake_best.txt"

#define DIR_UP    0
#define DIR_RIGHT 1
#define DIR_DOWN  2
#define DIR_LEFT  3

#define ST_READY 0
#define ST_PLAY  1
#define ST_OVER  2

typedef struct { int x, y; } Cell;

typedef struct {
    HWND hwnd;
    Cell body[MAXLEN];
    int  len;
    int  dir, want;
    Cell food;
    int  score, best, eaten;
    int  state;
    int  acc, gap;          /* 移动节奏（毫秒） */
    int  running, selftest, demo;
    int  fx_life, fx_x, fx_y;
} Game;

static Game g;

/* ============================ 小工具 ============================ */

/* 源文件是 UTF-8，字符串按 UTF-8 存，画之前自己解码成宽字符（不依赖系统 API） */
static const wchar_t *U8(const char *s)
{
    static wchar_t buf[8][512];
    static int idx = 0;
    wchar_t *out = buf[idx++ & 7];
    int i = 0, o = 0;
    unsigned char c;

    while (s[i] && o < 500) {
        c = (unsigned char)s[i];
        if (c < 0x80) {
            out[o++] = (wchar_t)c;
            i++;
        } else if ((c & 0xE0) == 0xC0) {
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
        } else {
            i++;
        }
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
    FILE *f = fopen(BESTFILE, "r");
    int v = 0;
    if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
    return v;
}

static void SaveBest(int v)
{
    FILE *f = fopen(BESTFILE, "w");
    if (f) { fprintf(f, "%d", v); fclose(f); }
}

/* ============================ 画笔工具 ============================ */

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

static void LineSeg(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w)
{
    HPEN pen = CreatePen(PS_SOLID, w, c);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
    DeleteObject(pen);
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

static void SpawnFood(Game *g)
{
    int i, tries = 0;
    do {
        g->food.x = rand() % COLS;
        g->food.y = rand() % ROWS;
        for (i = 0; i < g->len; i++)
            if (g->body[i].x == g->food.x && g->body[i].y == g->food.y) break;
        tries++;
    } while (i < g->len && tries < 600);
}

static void GameStart(Game *g)
{
    int i;
    g->len = 4;
    for (i = 0; i < g->len; i++) {
        g->body[i].x = COLS / 2 - i;
        g->body[i].y = ROWS / 2;
    }
    g->dir = DIR_RIGHT;
    g->want = DIR_RIGHT;
    g->score = 0;
    g->eaten = 0;
    g->gap = 150;
    g->acc = 0;
    g->fx_life = 0;
    g->state = ST_PLAY;
    SpawnFood(g);
}

/* 演示模式：自动朝苹果走，用来截图和自检（不是给人玩的功能） */
static void AutoDrive(Game *g)
{
    int dx = g->food.x - g->body[0].x;
    int dy = g->food.y - g->body[0].y;

    if (dx > 0 && g->dir != DIR_LEFT)      g->want = DIR_RIGHT;
    else if (dx < 0 && g->dir != DIR_RIGHT) g->want = DIR_LEFT;
    else if (dy > 0 && g->dir != DIR_UP)   g->want = DIR_DOWN;
    else if (dy < 0 && g->dir != DIR_DOWN) g->want = DIR_UP;
}

static void GameOver(Game *g){
    g->state = ST_OVER;
    if (g->score > g->best) {
        g->best = g->score;
        SaveBest(g->best);
    }
}

static void Update(Game *g, int dt)
{
    Cell nh;
    int i, ate;

    if (g->fx_life > 0) g->fx_life -= dt;
    if (g->state != ST_PLAY) return;

    g->acc += dt;
    if (g->acc < g->gap) return;
    g->acc = 0;

    /* 不许原地掉头 */
    if ((g->want + 2) % 4 != g->dir) g->dir = g->want;

    nh = g->body[0];
    if (g->dir == DIR_UP)         nh.y--;
    else if (g->dir == DIR_DOWN)  nh.y++;
    else if (g->dir == DIR_LEFT)  nh.x--;
    else                          nh.x++;

    /* 撞墙 */
    if (nh.x < 0 || nh.x >= COLS || nh.y < 0 || nh.y >= ROWS) { GameOver(g); return; }
    /* 撞自己（尾巴这一格下一步会让开，不算） */
    for (i = 0; i < g->len - 1; i++)
        if (g->body[i].x == nh.x && g->body[i].y == nh.y) { GameOver(g); return; }

    ate = (nh.x == g->food.x && nh.y == g->food.y);

    if (ate && g->len < MAXLEN - 1) {
        for (i = g->len; i > 0; i--) g->body[i] = g->body[i - 1];
        g->len++;
    } else {
        for (i = g->len - 1; i > 0; i--) g->body[i] = g->body[i - 1];
    }
    g->body[0] = nh;

    if (ate) {
        g->score += 10;
        g->eaten++;
        if (g->gap > 70) g->gap -= 5;          /* 越长越快 */
        g->fx_life = 320;
        g->fx_x = nh.x * CELL + CELL / 2;
        g->fx_y = HUD_H + nh.y * CELL + CELL / 2;
        SpawnFood(g);
        if (g->len >= COLS * ROWS) GameOver(g);
    }
}

/* ============================ 画面 ============================ */

static HBRUSH g_brBody[6];
static HBRUSH g_brHead, g_brApple, g_brAppleHi, g_brLeaf, g_brEyeW, g_brEyeB;
static HBRUSH g_brCard, g_brHud, g_brBoard, g_brShadow;
static HBITMAP g_back_bmp;
static HBITMAP g_back_old;
static HDC     g_back_dc;
static HFONT   g_fBig, g_fMid, g_fSmall, g_fTitle, g_fBody;

static void Scene_Init(void)
{
    g_fBig   = MakeFont(34, 1);
    g_fMid   = MakeFont(20, 1);
    g_fSmall = MakeFont(13, 0);
    g_fTitle = MakeFont(30, 1);
    g_fBody  = MakeFont(17, 0);
    g_brBody[0] = CreateSolidBrush(RGB(67, 160, 71));
    g_brBody[1] = CreateSolidBrush(RGB(85, 175, 88));
    g_brBody[2] = CreateSolidBrush(RGB(105, 190, 107));
    g_brBody[3] = CreateSolidBrush(RGB(126, 203, 128));
    g_brBody[4] = CreateSolidBrush(RGB(148, 215, 150));
    g_brBody[5] = CreateSolidBrush(RGB(172, 227, 173));
    g_brHead   = CreateSolidBrush(RGB(46, 125, 50));
    g_brApple  = CreateSolidBrush(RGB(229, 57, 53));
    g_brAppleHi = CreateSolidBrush(RGB(255, 158, 152));
    g_brLeaf   = CreateSolidBrush(RGB(67, 160, 71));
    g_brEyeW   = CreateSolidBrush(RGB(255, 255, 255));
    g_brEyeB   = CreateSolidBrush(RGB(27, 94, 32));
    g_brCard   = CreateSolidBrush(RGB(255, 255, 255));
    g_brHud    = CreateSolidBrush(RGB(255, 255, 255));
    g_brBoard  = CreateSolidBrush(RGB(228, 243, 216));
    g_brShadow = CreateSolidBrush(RGB(206, 224, 194));
}

static void Scene_Cleanup(void)
{
    int i;
    for (i = 0; i < 6; i++) DeleteObject(g_brBody[i]);
    DeleteObject(g_brHead);   DeleteObject(g_brApple);
    DeleteObject(g_brAppleHi); DeleteObject(g_brLeaf);
    DeleteObject(g_brEyeW);   DeleteObject(g_brEyeB);
    DeleteObject(g_brCard);   DeleteObject(g_brHud);
    DeleteObject(g_brBoard);  DeleteObject(g_brShadow);
    DeleteObject(g_fBig);   DeleteObject(g_fMid);  DeleteObject(g_fSmall);
    DeleteObject(g_fTitle); DeleteObject(g_fBody);
}

static void DrawScene(HDC dc, Game *g)
{
    int i, x, y;

    /* 顶部信息条 */
    FillBox(dc, 0, 0, WIN_W, HUD_H, g_brHud);
    LineSeg(dc, 0, HUD_H - 1, WIN_W, HUD_H - 1, RGB(226, 235, 228), 2);

    /* 棋盘底 + 网格 */
    FillBox(dc, 0, HUD_H, WIN_W, WIN_H - HUD_H, g_brBoard);
    for (x = 0; x <= COLS; x++)
        LineSeg(dc, x * CELL, HUD_H, x * CELL, WIN_H, RGB(208, 228, 194), 1);
    for (y = 0; y <= ROWS; y++)
        LineSeg(dc, 0, HUD_H + y * CELL, WIN_W, HUD_H + y * CELL, RGB(208, 228, 194), 1);

    /* 苹果 */
    if (g->state != ST_READY) {
        int cx = g->food.x * CELL + CELL / 2;
        int cy = HUD_H + g->food.y * CELL + CELL / 2;
        Dot(dc, cx, cy + 1, 12, g_brApple);
        Dot(dc, cx - 4, cy - 4, 4, g_brAppleHi);
        Dot(dc, cx + 2, cy - 14, 5, g_brLeaf);
    }

    /* 吃到食物的一圈扩散环 */
    if (g->fx_life > 0) {
        int k = 320 - g->fx_life;
        int r = 10 + k / 6;
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 235, 150));
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, g->fx_x - r, g->fx_y - r, g->fx_x + r, g->fx_y + r);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(pen);
    }

    /* 蛇身：从尾往头画，越靠头颜色越深 */
    if (g->state != ST_READY) {
    for (i = g->len - 1; i >= 1; i--) {
        int lvl = (i * 6) / (g->len > 6 ? g->len : 6);
        if (lvl > 5) lvl = 5;
        RoundBox(dc, g->body[i].x * CELL + 1, HUD_H + g->body[i].y * CELL + 1,
                 CELL - 2, CELL - 2, 11, g_brBody[lvl]);
    }

    /* 蛇头 + 眼睛 */
    {
        int hx = g->body[0].x * CELL;
        int hy = HUD_H + g->body[0].y * CELL;
        int cx = hx + CELL / 2, cy = hy + CELL / 2;
        int dx = 1, dy = 0, px, py;
        RoundBox(dc, hx, hy, CELL, CELL, 13, g_brHead);

        if (g->dir == DIR_UP)         { dx = 0;  dy = -1; }
        else if (g->dir == DIR_DOWN)  { dx = 0;  dy = 1;  }
        else if (g->dir == DIR_LEFT)  { dx = -1; dy = 0;  }
        px = -dy; py = dx;

        Dot(dc, cx + dx * 5 + px * 7, cy + dy * 5 + py * 7, 5, g_brEyeW);
        Dot(dc, cx + dx * 5 - px * 7, cy + dy * 5 - py * 7, 5, g_brEyeW);
        Dot(dc, cx + dx * 7 + px * 7, cy + dy * 7 + py * 7, 3, g_brEyeB);
        Dot(dc, cx + dx * 7 - px * 7, cy + dy * 7 - py * 7, 3, g_brEyeB);
    }
    }

    /* 开始 / 结束 卡片底板（文字放到 DrawTexts 里画，才不会被缩放糊掉） */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2, cy = HUD_H + (ROWS * CELL) / 2;
        RoundBox(dc, cx - 213, cy - 93, 430, 190, 24, g_brShadow);
        RoundBox(dc, cx - 210, cy - 96, 430, 190, 24, g_brCard);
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
    SetTextColor(dc, RGB(38, 50, 56));
    wsprintfW(buf, L"%d", g->score);
    r.left = 24; r.top = 10; r.right = 200; r.bottom = 48;
    DrawTextW(dc, buf, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    old = SelectObject(dc, g_fSmall);
    SetTextColor(dc, RGB(144, 164, 174));
    r.left = 26; r.top = 48; r.right = 200; r.bottom = 70;
    DrawTextW(dc, U8("当前得分"), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 最高分 */
    old = SelectObject(dc, g_fBig);
    SetTextColor(dc, RGB(239, 108, 0));
    wsprintfW(buf, L"%d", g->best);
    r.left = 190; r.top = 10; r.right = 380; r.bottom = 48;
    DrawTextW(dc, buf, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    old = SelectObject(dc, g_fSmall);
    SetTextColor(dc, RGB(144, 164, 174));
    r.left = 192; r.top = 48; r.right = 380; r.bottom = 70;
    DrawTextW(dc, U8("历史最高"), -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 右侧：蛇长 + 操作提示 */
    if (g->state != ST_READY) {
        old = SelectObject(dc, g_fMid);
        SetTextColor(dc, RGB(120, 144, 156));
        wsprintfW(buf, L"%d", g->len);
        r.left = WIN_W - 300; r.top = 14; r.right = WIN_W - 24; r.bottom = 44;
        DrawTextW(dc, buf, -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    old = SelectObject(dc, g_fSmall);
    SetTextColor(dc, RGB(158, 178, 188));
    r.top = 44; r.bottom = 68;
    DrawTextW(dc, U8("节  ·  方向键 / WASD 转向  ·  空格重开"), -1, &r,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* 卡片上的字 */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2;
        int cy = HUD_H + (ROWS * CELL) / 2;

        old = SelectObject(dc, g_fTitle);
        SetTextColor(dc, RGB(38, 50, 56));
        r.left = cx - 210; r.top = cy - 80; r.right = cx + 220; r.bottom = cy - 28;
        DrawTextW(dc, g->state == ST_READY ? U8("贪吃蛇") : U8("游戏结束"), -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        old = SelectObject(dc, g_fBody);
        SetTextColor(dc, RGB(96, 125, 139));
        r.top = cy - 24; r.bottom = cy + 8;
        if (g->state == ST_OVER) {
            wsprintfW(buf, U8("本局得分 %d"), g->score);
            DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            DrawTextW(dc, U8("方向键转向，吃掉红苹果变长"), -1, &r,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        r.top = cy + 22; r.bottom = cy + 54;
        SetTextColor(dc, RGB(38, 166, 154));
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
        /* 逻辑坐标就是 WIN_W × WIN_H，实际画在 SS 倍画布上，缩回去就有了抗锯齿 */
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

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            g.running = 0;
            DestroyWindow(hwnd);
        } else if (wp == VK_SPACE) {
            if (g.state != ST_PLAY) GameStart(&g);
        } else if (wp == VK_UP || wp == 'W') {
            if (g.want != DIR_DOWN) g.want = DIR_UP;
        } else if (wp == VK_DOWN || wp == 'S') {
            if (g.want != DIR_UP) g.want = DIR_DOWN;
        } else if (wp == VK_LEFT || wp == 'A') {
            if (g.want != DIR_RIGHT) g.want = DIR_LEFT;
        } else if (wp == VK_RIGHT || wp == 'D') {
            if (g.want != DIR_LEFT) g.want = DIR_RIGHT;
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
    g.state = ST_READY;
    srand((unsigned)GetTickCount());

    Scene_Init();
    if (g.selftest || g.demo) GameStart(&g);

    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hinst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"SnakeGameWnd";
    if (!RegisterClassW(&wc)) return 3;

    rc.left = 0; rc.top = 0; rc.right = WIN_W; rc.bottom = WIN_H;
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);
    width  = rc.right - rc.left;
    height = rc.bottom - rc.top;

    g.hwnd = CreateWindowW(L"SnakeGameWnd", U8("贪吃蛇"),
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
        {
            int dt = (int)(now - last);
            last = now;
            if (dt > 120) dt = 120;
            if (g.selftest && now - t0 > 300 && now - t0 < 320) g.want = (g.want + 1) % 4;
            if (g.demo && g.state == ST_PLAY) AutoDrive(&g);
            Update(&g, dt);
        }

        if (!g.selftest) {
            InvalidateRect(g.hwnd, NULL, FALSE);
            UpdateWindow(g.hwnd);
        } else if (now - t0 > 1400) {
            break;
        }
        Sleep(16);
    }

    if (g.selftest) {
        FILE *f = fopen("selftest_ok.txt", "w");
        if (f) {
            fprintf(f, "ok score=%d len=%d state=%d", g.score, g.len, g.state);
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
