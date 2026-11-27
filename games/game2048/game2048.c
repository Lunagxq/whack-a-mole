/*
 * game2048.c —— 2048
 *
 * 纯 C + Win32 GDI 手写，画面全部由代码绘制，不加载任何图片素材。
 *
 * 编译（三选一，在文件所在目录执行）：
 *   gcc game2048.c -o game2048.exe -lgdi32 -luser32 -lkernel32 -mwindows
 *   tcc game2048.c -o game2048.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows
 *   cl  game2048.c /Fe:game2048.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS
 *
 * 操作：方向键 / WASD 移动，空格重开，Esc 退出。
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N       4
#define CELL    110
#define GAP     12
#define BOARD   (N * CELL + (N - 1) * GAP)      /* 476 */
#define MARGIN  24
#define HUD_H   150
#define WIN_W   (BOARD + MARGIN * 2)            /* 524 */
#define WIN_H   (HUD_H + BOARD + MARGIN)        /* 650 */
#define SS      2

#define ST_PLAY 1
#define ST_WIN  2
#define ST_OVER 3

typedef struct {
    HWND hwnd;
    int  board[N][N];
    int  score, best, gained;
    int  state;
    int  running, selftest, demo;
    int  pop_x, pop_y, pop_life;   /* 新方块冒出来的小动画 */
    int  win_shown;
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
    FILE *f = fopen("game2048_best.txt", "r");
    int v = 0;
    if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
    return v;
}

static void SaveBest(int v)
{
    FILE *f = fopen("game2048_best.txt", "w");
    if (f) { fprintf(f, "%d", v); fclose(f); }
}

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

/* ============================ 逻辑 ============================ */

static int CellX(int c) { return MARGIN + c * (CELL + GAP); }
static int CellY(int r) { return HUD_H + r * (CELL + GAP); }

static void AddRandom(Game *g)
{
    int empty[N * N][2];
    int n = 0, i, r, c, pick;

    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++)
            if (g->board[r][c] == 0) { empty[n][0] = r; empty[n][1] = c; n++; }

    if (n == 0) return;

    pick = rand() % n;
    g->board[empty[pick][0]][empty[pick][1]] = (rand() % 10 == 0) ? 4 : 2;
    g->pop_x = CellX(empty[pick][1]);
    g->pop_y = CellY(empty[pick][0]);
    g->pop_life = 180;
    (void)i;
}

static void GameStart(Game *g)
{
    int r, c;
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++) g->board[r][c] = 0;
    g->score = 0;
    g->gained = 0;
    g->state = ST_PLAY;
    g->win_shown = 0;
    g->pop_life = 0;
    AddRandom(g);
    AddRandom(g);
}

/* 把一条线上的数往"前"压，返回有没有动 */
static int CompressLine(int *line, int *gain)
{
    int tmp[N], i, j = 0, changed = 0;

    for (i = 0; i < N; i++) if (line[i]) tmp[j++] = line[i];
    for (; j < N; j++) tmp[j] = 0;

    for (i = 0; i < N - 1; i++) {
        if (tmp[i] != 0 && tmp[i] == tmp[i + 1]) {
            tmp[i] *= 2;
            tmp[i + 1] = 0;
            *gain += tmp[i];
            i++;
        }
    }

    j = 0;
    {
        int tmp2[N];
        for (i = 0; i < N; i++) if (tmp[i]) tmp2[j++] = tmp[i];
        for (; j < N; j++) tmp2[j] = 0;
        for (i = 0; i < N; i++) {
            if (line[i] != tmp2[i]) changed = 1;
            line[i] = tmp2[i];
        }
    }
    return changed;
}

/* dir: 0 上 1 右 2 下 3 左 */
static int Move(Game *g, int dir)
{
    int line[N], i, k, gain = 0, moved = 0;

    for (k = 0; k < N; k++) {
        for (i = 0; i < N; i++) {
            if (dir == 3)      line[i] = g->board[k][i];            /* 左：按行取，正向 */
            else if (dir == 1) line[i] = g->board[k][N - 1 - i];    /* 右：按行取，反向 */
            else if (dir == 0) line[i] = g->board[i][k];            /* 上：按列取，正向 */
            else               line[i] = g->board[N - 1 - i][k];    /* 下：按列取，反向 */
        }

        if (CompressLine(line, &gain)) moved = 1;

        for (i = 0; i < N; i++) {
            if (dir == 3)      g->board[k][i] = line[i];
            else if (dir == 1) g->board[k][N - 1 - i] = line[i];
            else if (dir == 0) g->board[i][k] = line[i];
            else               g->board[N - 1 - i][k] = line[i];
        }
    }

    if (moved) {
        g->score += gain;
        g->gained = gain;
        AddRandom(g);
    }
    return moved;
}

static int CanMove(Game *g)
{
    int r, c;
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++) {
            if (g->board[r][c] == 0) return 1;
            if (c + 1 < N && g->board[r][c] == g->board[r][c + 1]) return 1;
            if (r + 1 < N && g->board[r][c] == g->board[r + 1][c]) return 1;
        }
    return 0;
}

static void CheckState(Game *g)
{
    int r, c;
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++)
            if (g->board[r][c] >= 2048 && !g->win_shown) {
                g->win_shown = 1;
                g->state = ST_WIN;
            }

    if (!CanMove(g)) {
        g->state = ST_OVER;
        if (g->score > g->best) { g->best = g->score; SaveBest(g->best); }
    }
}

/* ============================ 画面 ============================ */

static HBRUSH g_brPage, g_brBoard, g_brEmpty, g_brCard, g_brShadow;
static HBRUSH g_brTile[12];
static HBITMAP g_back_bmp, g_back_old;
static HDC     g_back_dc;
static HFONT   g_fTitle, g_fScore, g_fLabel, g_fBody, g_fTile;

static void Scene_Init(void)
{
    g_brPage   = CreateSolidBrush(RGB(250, 248, 239));
    g_brBoard  = CreateSolidBrush(RGB(187, 173, 160));
    g_brEmpty  = CreateSolidBrush(RGB(205, 193, 180));
    g_brCard   = CreateSolidBrush(RGB(143, 122, 102));
    g_brShadow = CreateSolidBrush(RGB(230, 225, 212));

    g_brTile[0]  = CreateSolidBrush(RGB(238, 228, 218));   /* 2 */
    g_brTile[1]  = CreateSolidBrush(RGB(237, 224, 200));   /* 4 */
    g_brTile[2]  = CreateSolidBrush(RGB(242, 177, 121));   /* 8 */
    g_brTile[3]  = CreateSolidBrush(RGB(245, 149, 99));    /* 16 */
    g_brTile[4]  = CreateSolidBrush(RGB(246, 124, 95));    /* 32 */
    g_brTile[5]  = CreateSolidBrush(RGB(246, 94, 59));     /* 64 */
    g_brTile[6]  = CreateSolidBrush(RGB(237, 207, 114));   /* 128 */
    g_brTile[7]  = CreateSolidBrush(RGB(237, 204, 97));    /* 256 */
    g_brTile[8]  = CreateSolidBrush(RGB(237, 200, 80));    /* 512 */
    g_brTile[9]  = CreateSolidBrush(RGB(237, 197, 63));    /* 1024 */
    g_brTile[10] = CreateSolidBrush(RGB(237, 194, 46));    /* 2048 */
    g_brTile[11] = CreateSolidBrush(RGB(60, 58, 50));      /* 更大 */

    g_fTitle = MakeFont(48, 1);
    g_fScore = MakeFont(26, 1);
    g_fLabel = MakeFont(12, 0);
    g_fBody  = MakeFont(15, 0);
}

static void Scene_Cleanup(void)
{
    int i;
    DeleteObject(g_brPage);  DeleteObject(g_brBoard);
    DeleteObject(g_brEmpty); DeleteObject(g_brCard);
    DeleteObject(g_brShadow);
    for (i = 0; i < 12; i++) DeleteObject(g_brTile[i]);
    DeleteObject(g_fTitle); DeleteObject(g_fScore);
    DeleteObject(g_fLabel); DeleteObject(g_fBody);
    if (g_fTile) { DeleteObject(g_fTile); g_fTile = NULL; }
}

static int TileIndex(int v)
{
    int k = 0, x = v;
    while (x > 2) { x /= 2; k++; }
    if (k > 11) k = 11;
    return k;
}

static void DrawScene(HDC dc, Game *g)
{
    int r, c, v, idx;

    FillBox(dc, 0, 0, WIN_W, WIN_H, g_brPage);

    /* 棋盘底 */
    RoundBox(dc, MARGIN - GAP / 2, HUD_H - GAP / 2,
             BOARD + GAP, BOARD + GAP, 16, g_brBoard);

    for (r = 0; r < N; r++) {
        for (c = 0; c < N; c++) {
            v = g->board[r][c];
            idx = v ? TileIndex(v) : -1;
            if (v == 0) {
                RoundBox(dc, CellX(c), CellY(r), CELL, CELL, 10, g_brEmpty);
            } else {
                int pad = 0;
                if (g->pop_life > 0 && CellX(c) == g->pop_x && CellY(r) == g->pop_y)
                    pad = g->pop_life / 30;      /* 刚出现的方块稍微内缩，像弹出来 */
                RoundBox(dc, CellX(c) + pad, CellY(r) + pad,
                         CELL - pad * 2, CELL - pad * 2, 10, g_brTile[idx]);
            }
        }
    }

    /* 顶部两个分数卡片 */
    RoundBox(dc, WIN_W - MARGIN - 210, 44, 100, 62, 10, g_brCard);
    RoundBox(dc, WIN_W - MARGIN - 100, 44, 100, 62, 10, g_brCard);

    /* 结束/达成的遮罩卡片 */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2, cy = HUD_H + BOARD / 2;
        RoundBox(dc, cx - 173, cy - 83, 350, 170, 18, g_brShadow);
        RoundBox(dc, cx - 176, cy - 86, 350, 170, 18, g_brPage);
    }
}

static void DrawTexts(HDC dc, Game *g)
{
    wchar_t buf[64];
    RECT r;
    HGDIOBJ old;
    int r2, c2;

    SetBkMode(dc, TRANSPARENT);

    /* 标题 */
    old = SelectObject(dc, g_fTitle);
    SetTextColor(dc, RGB(119, 110, 101));
    r.left = MARGIN; r.top = 26; r.right = 260; r.bottom = 82;
    DrawTextW(dc, L"2048", -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 分数 */
    SetTextColor(dc, RGB(250, 248, 239));
    old = SelectObject(dc, g_fScore);
    wsprintfW(buf, L"%d", g->score);
    r.left = WIN_W - MARGIN - 210; r.top = 50; r.right = WIN_W - MARGIN - 110; r.bottom = 84;
    DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    wsprintfW(buf, L"%d", g->best);
    r.left = WIN_W - MARGIN - 100; r.right = WIN_W - MARGIN;
    DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    old = SelectObject(dc, g_fLabel);
    SetTextColor(dc, RGB(238, 228, 218));
    r.top = 84; r.bottom = 104;
    r.left = WIN_W - MARGIN - 210; r.right = WIN_W - MARGIN - 110;
    DrawTextW(dc, U8("得分"), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    r.left = WIN_W - MARGIN - 100; r.right = WIN_W - MARGIN;
    DrawTextW(dc, U8("最高"), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* 提示行 */
    old = SelectObject(dc, g_fBody);
    SetTextColor(dc, RGB(143, 122, 102));
    r.left = MARGIN; r.top = 106; r.right = WIN_W - MARGIN; r.bottom = 132;
    DrawTextW(dc, U8("方向键 / WASD 移动，一样的数字碰在一起就合并"), -1, &r,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 方块里的数字 */
    for (r2 = 0; r2 < N; r2++) {
        for (c2 = 0; c2 < N; c2++) {
            int v = g->board[r2][c2];
            int len, fs, pad = 0;
            if (v == 0) continue;

            len = 1;
            if (v >= 10) len = 2;
            if (v >= 100) len = 3;
            if (v >= 1000) len = 4;
            if (v >= 10000) len = 5;
            fs = (len <= 2) ? 46 : (len == 3 ? 38 : (len == 4 ? 30 : 24));

            if (g_fTile) DeleteObject(g_fTile);
            g_fTile = MakeFont(fs, 1);
            old = SelectObject(dc, g_fTile);

            SetTextColor(dc, (v <= 4) ? RGB(119, 110, 101) : RGB(250, 248, 239));

            if (g->pop_life > 0 && CellX(c2) == g->pop_x && CellY(r2) == g->pop_y)
                pad = g->pop_life / 30;

            wsprintfW(buf, L"%d", v);
            r.left = CellX(c2) + pad; r.top = CellY(r2) + pad;
            r.right = CellX(c2) + CELL - pad; r.bottom = CellY(r2) + CELL - pad;
            DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    /* 结束卡片文字 */
    if (g->state != ST_PLAY) {
        int cx = WIN_W / 2;
        int cy = HUD_H + BOARD / 2;

        old = SelectObject(dc, g_fScore);
        SetTextColor(dc, RGB(119, 110, 101));
        r.left = cx - 176; r.top = cy - 66; r.right = cx + 174; r.bottom = cy - 18;
        DrawTextW(dc, g->state == ST_WIN ? U8("合出 2048 了") : U8("没有可走的步了"), -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        old = SelectObject(dc, g_fBody);
        SetTextColor(dc, RGB(143, 122, 102));
        wsprintfW(buf, U8("本局得分 %d"), g->score);
        r.top = cy - 12; r.bottom = cy + 18;
        DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SetTextColor(dc, RGB(242, 177, 121));
        r.top = cy + 30; r.bottom = cy + 66;
        DrawTextW(dc, g->state == ST_WIN ? U8("按空格继续玩") : U8("按空格再来一局"), -1, &r,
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

static void DoMove(int dir)
{
    if (g.state == ST_WIN) { g.state = ST_PLAY; return; }
    if (g.state != ST_PLAY) return;
    if (Move(&g, dir)) CheckState(&g);
    if (g.score > g.best) g.best = g.score;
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
        if (wp == VK_ESCAPE) { g.running = 0; DestroyWindow(hwnd); }
        else if (wp == VK_SPACE) { GameStart(&g); }
        else if (wp == VK_UP || wp == 'W')    DoMove(0);
        else if (wp == VK_RIGHT || wp == 'D') DoMove(1);
        else if (wp == VK_DOWN || wp == 'S')  DoMove(2);
        else if (wp == VK_LEFT || wp == 'A')  DoMove(3);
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
    DWORD last, now, t0, tmove;

    memset(&wc, 0, sizeof(wc));
    memset(&g, 0, sizeof(g));
    g.selftest = (strstr(cmdline, "--selftest") != NULL);
    g.demo     = (strstr(cmdline, "--demo") != NULL);

    g.best = LoadBest();
    srand((unsigned)GetTickCount());

    Scene_Init();
    GameStart(&g);
    if (!g.selftest && !g.demo) g.state = ST_PLAY;

    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hinst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = L"Game2048Wnd";
    if (!RegisterClassW(&wc)) return 3;

    rc.left = 0; rc.top = 0; rc.right = WIN_W; rc.bottom = WIN_H;
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);
    width  = rc.right - rc.left;
    height = rc.bottom - rc.top;

    g.hwnd = CreateWindowW(L"Game2048Wnd", U8("2048"),
                           WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                           NULL, NULL, hinst, NULL);
    if (g.hwnd == NULL) return 4;

    ShowWindow(g.hwnd, show);
    UpdateWindow(g.hwnd);

    g.running = 1;
    t0 = GetTickCount();
    last = t0;
    tmove = t0;

    while (g.running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g.running = 0; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g.running) break;

        now = GetTickCount();
        if (g.pop_life > 0) g.pop_life -= (int)(now - last);
        last = now;

        /* 演示 / 自检：自己随机走 */
        if ((g.selftest || g.demo) && now - tmove > 140) {
            tmove = now;
            DoMove(rand() % 4);
        }

        if (!g.selftest) {
            InvalidateRect(g.hwnd, NULL, FALSE);
            UpdateWindow(g.hwnd);
        } else if (now - t0 > 1500) {
            break;
        }
        Sleep(16);
    }

    if (g.selftest) {
        FILE *f = fopen("selftest_ok.txt", "w");
        if (f) {
            fprintf(f, "ok score=%d best=%d state=%d", g.score, g.best, g.state);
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
